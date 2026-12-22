/* ---------------------------------------------------------------------
 * Copyright (c) 2025 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   June 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file tar_slice_volume_reader.cpp
 * @brief TarSliceVolumeReader: the tar slice-stack volume reader behind the public functions in
 * tar_slice_volume_loader.h.
 */

#include "tar_slice_volume_reader.h"

#include "vertexnova/io/volume/tar_slice_volume_loader.h"
#include "vertexnova/io/volume/volume_format.h"

#include "vertexnova/io/archive/gzip.h"
#include "vertexnova/io/archive/tar_reader.h"
#include "vertexnova/io/common/binary_io.h"
#include "vertexnova/io/common/safe_size.h"
#include "vertexnova/io/common/status.h"
#include "vertexnova/logging/logging.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace {

CREATE_VNE_LOGGER_CATEGORY("vne.io.volume.tar_slice_volume_loader")

// A tar of slices is the voxel data plus one 512-byte header and up to 511 bytes of padding per member.
constexpr std::uint64_t kMaxTarOverheadBytes = 64ULL * 1024ULL * 1024ULL;

using vne::io::archive::TarEntry;

/**
 * The archive and a by-name index (into reader.entries()) of the members that can be slices: non-empty regular
 * files. A name stored twice maps to its last non-empty member.
 */
struct TarArchive {
    vne::io::archive::TarReader reader;
    std::unordered_map<std::string, std::size_t> index;

    [[nodiscard]] const TarEntry& entry(const std::size_t i) const { return reader.entries()[i]; }
};

/** Reads (and for .tar.gz / .tgz decompresses, once) the archive and indexes its members. */
[[nodiscard]] vne::io::Status readTarArchive(const std::string& path, TarArchive& out) {
    out = TarArchive{};
    const vne::io::volume::VolumePathDescriptor desc = vne::io::volume::parseVolumePath(path);
    if (desc.archive != vne::io::volume::VolumeArchive::eTar) {
        return vne::io::Status::create(vne::io::ErrorCode::eUnsupportedFormat,
                                       "expected a .tar, .tar.gz or .tgz archive",
                                       path,
                                       "TarSliceVolumeLoader");
    }
    std::vector<std::uint8_t> bytes;
    if (desc.compression == vne::io::volume::VolumeCompression::eGzip) {
        vne::io::Result<std::vector<std::uint8_t>> gz =
            vne::io::archive::decompressGzipFile(path, vne::io::kMaxVolumeBytes + kMaxTarOverheadBytes);
        if (!gz.ok()) {
            return gz.status;
        }
        bytes = std::move(gz.value);
    } else {
        const vne::io::Status st = vne::io::binaryio::readFile(path, bytes);
        if (!st.ok()) {
            return st;
        }
    }
    vne::io::Result<vne::io::archive::TarReader> tar = vne::io::archive::TarReader::fromBytes(std::move(bytes));
    if (!tar.ok()) {
        tar.status.path = path;
        return tar.status;
    }
    out.reader = std::move(tar.value);
    const std::vector<TarEntry>& entries = out.reader.entries();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].size > 0U) {
            out.index[entries[i].name] = i;
        }
    }
    return vne::io::Status::okStatus();
}

[[nodiscard]] std::string sliceMemberName(const vne::io::volume::TarSliceVolumeLayout& layout, const int slice_index) {
    return layout.member_subdirectory + layout.member_prefix + std::to_string(slice_index);
}

struct SliceGroup {
    std::string prefix;
    std::string subdir;
    int first_index = 0;
    int last_index = 0;
    std::uint64_t slice_bytes = 0;
    std::size_t member_count = 0;
    bool is_uniform_size = true;
};

/**
 * Splits "dir/prefix123" into subdir "dir/", prefix "prefix" and index 123 (digits must run to the end).
 *
 * With a non-empty @p wanted_prefix the member must start with exactly that prefix and the index is whatever digits
 * follow it, so a prefix that itself ends in a digit ("s0" for "s01", "s02") still matches. Without one, the prefix
 * ends at the first digit.
 */
[[nodiscard]] bool parseSliceMember(const std::string& name,
                                    const std::string& wanted_prefix,
                                    std::string& out_prefix,
                                    std::string& out_subdir,
                                    int& out_index) {
    if (name.empty()) {
        return false;
    }
    const std::size_t slash = name.find_last_of('/');
    const std::string tail = (slash == std::string::npos) ? name : name.substr(slash + 1U);
    std::size_t digit_start = std::string::npos;
    if (!wanted_prefix.empty()) {
        if (tail.size() <= wanted_prefix.size() || tail.compare(0, wanted_prefix.size(), wanted_prefix) != 0) {
            return false;
        }
        digit_start = wanted_prefix.size();
    } else {
        digit_start = tail.find_first_of("0123456789");
        if (digit_start == std::string::npos || (slash == std::string::npos && digit_start == 0)) {
            return false;
        }
    }
    if (tail[digit_start] < '0' || tail[digit_start] > '9') {
        return false;  // "-0" or "+1" would parse as a number but is not a slice suffix
    }
    int value = 0;
    const char* first = tail.data() + digit_start;
    const char* last = tail.data() + tail.size();
    const auto [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || ptr != last || value < 0) {
        return false;  // overflow, trailing characters, or not a number
    }
    out_subdir = (slash == std::string::npos) ? std::string() : name.substr(0, slash + 1U);
    out_prefix = tail.substr(0, digit_start);
    out_index = value;
    return true;
}

/**
 * Fills whichever of @p inout_width / @p inout_height is unset (<= 0) from the slice size. A dimension that is set
 * is never changed: with one set the other is the quotient, with neither set the slice is assumed square.
 */
[[nodiscard]] bool inferSliceDimensions(const std::uint64_t slice_bytes,
                                        const std::size_t bytes_per_voxel,
                                        int& inout_width,
                                        int& inout_height) {
    if (bytes_per_voxel == 0U || slice_bytes % bytes_per_voxel != 0U) {
        return false;
    }
    const std::uint64_t voxel_count = slice_bytes / bytes_per_voxel;
    if (inout_width > 0 && inout_height > 0) {
        return true;
    }
    if (inout_width > 0 || inout_height > 0) {
        const auto known = static_cast<std::uint64_t>(inout_width > 0 ? inout_width : inout_height);
        const std::uint64_t other = voxel_count / known;
        if (voxel_count % known != 0U || other == 0U || other > static_cast<std::uint64_t>(INT_MAX)) {
            return false;
        }
        (inout_width > 0 ? inout_height : inout_width) = static_cast<int>(other);
        return true;
    }
    const auto side = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(voxel_count)));
    if (side == 0U || side > static_cast<std::uint64_t>(INT_MAX) || side * side != voxel_count) {
        return false;
    }
    inout_width = static_cast<int>(side);
    inout_height = static_cast<int>(side);
    return true;
}

/** Fills unset fields of @p inout_layout from the largest complete, contiguous run of equally sized slices. */
[[nodiscard]] bool detectFromIndex(const TarArchive& archive, vne::io::volume::TarSliceVolumeLayout& inout_layout) {
    std::unordered_map<std::string, SliceGroup> groups;
    for (const auto& [name, entry_index] : archive.index) {
        const TarEntry& entry = archive.entry(entry_index);
        std::string prefix;
        std::string subdir;
        int index_num = 0;
        if (!parseSliceMember(name, inout_layout.member_prefix, prefix, subdir, index_num)) {
            continue;
        }
        SliceGroup& group = groups[subdir + "|" + prefix];
        if (group.member_count == 0) {
            group.prefix = prefix;
            group.subdir = subdir;
            group.first_index = index_num;
            group.last_index = index_num;
            group.slice_bytes = entry.size;
        } else {
            group.first_index = std::min(group.first_index, index_num);
            group.last_index = std::max(group.last_index, index_num);
            group.is_uniform_size = group.is_uniform_size && group.slice_bytes == entry.size;
        }
        ++group.member_count;
    }

    const SliceGroup* best = nullptr;
    std::size_t best_depth = 0;
    for (const auto& [_, group] : groups) {
        // A prefix or folder the caller gave narrows the search; only unset fields are free to be detected.
        if ((!inout_layout.member_prefix.empty() && group.prefix != inout_layout.member_prefix)
            || (!inout_layout.member_subdirectory.empty() && group.subdir != inout_layout.member_subdirectory)) {
            continue;
        }
        const auto span =
            static_cast<std::uint64_t>(group.last_index) - static_cast<std::uint64_t>(group.first_index) + 1U;
        // A gap in the numbering (or a duplicate) means the run is not a complete volume.
        if (!group.is_uniform_size || span != group.member_count) {
            continue;
        }
        if (group.member_count > best_depth) {
            best_depth = group.member_count;
            best = &group;
        }
    }
    if (best == nullptr || best_depth > static_cast<std::size_t>(INT_MAX)) {
        return false;
    }

    if (inout_layout.member_prefix.empty()) {
        inout_layout.member_prefix = best->prefix;
    }
    if (inout_layout.member_subdirectory.empty()) {
        inout_layout.member_subdirectory = best->subdir;
    }
    if (inout_layout.first_slice_index < 0) {
        inout_layout.first_slice_index = best->first_index;
    }
    if (inout_layout.depth <= 0) {
        inout_layout.depth = static_cast<int>(best_depth);
    }
    const auto bpp = static_cast<std::size_t>(vne::io::volume::bytesPerVoxel(inout_layout.pixel_type));
    if (inout_layout.width <= 0 || inout_layout.height <= 0) {
        if (!inferSliceDimensions(best->slice_bytes, bpp, inout_layout.width, inout_layout.height)) {
            return false;
        }
    }
    return inout_layout.width > 0 && inout_layout.height > 0 && inout_layout.depth > 0;
}

[[nodiscard]] bool layoutIsComplete(const vne::io::volume::TarSliceVolumeLayout& layout) {
    return layout.width > 0 && layout.height > 0 && layout.depth > 0 && layout.first_slice_index >= 0;
}

}  // namespace

namespace vne::io::volume {

bool TarSliceVolumeReader::isExtensionSupported(const std::string& path) const {
    return parseVolumePath(path).archive == VolumeArchive::eTar;
}

bool TarSliceVolumeReader::detectLayout(const std::string& path, TarSliceVolumeLayout& inout_layout) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    try {
        TarArchive archive;
        if (const vne::io::Status st = readTarArchive(path, archive); !st.ok()) {
            // Keep the read failure (missing file, bad gzip, truncated tar) instead of calling it a dimension problem.
            return fail(st.code, "TarSliceVolumeLoader: " + st.message);
        }
        if (!detectFromIndex(archive, inout_layout)) {
            return fail(vne::io::ErrorCode::eInvalidDimensions,
                        "TarSliceVolumeLoader: no complete run of equally sized slices matches the layout");
        }
        return true;
    } catch (const std::bad_alloc&) {
        return fail(vne::io::ErrorCode::eOutOfMemory, "TarSliceVolumeLoader: out of memory");
    } catch (const std::exception& e) {
        return fail(vne::io::ErrorCode::eUnknown, std::string("TarSliceVolumeLoader: unexpected error: ") + e.what());
    }
}

bool TarSliceVolumeReader::load(const std::string& path, Volume& out_volume) {
    TarSliceVolumeLayout layout;
    return load(path, layout, out_volume);
}

bool TarSliceVolumeReader::load(const std::string& path, const TarSliceVolumeLayout& layout, Volume& out_volume) {
    last_error_.clear();
    last_error_code_ = vne::io::ErrorCode::eOk;
    out_volume = Volume{};
    try {
        if (loadImpl(path, layout, out_volume)) {
            return true;
        }
        out_volume = Volume{};
        return false;
    } catch (const std::bad_alloc&) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eOutOfMemory, "TarSliceVolumeLoader: out of memory");
    } catch (const std::exception& e) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eUnknown, std::string("TarSliceVolumeLoader: unexpected error: ") + e.what());
    }
}

bool TarSliceVolumeReader::loadImpl(const std::string& path,
                                    const TarSliceVolumeLayout& layout_in,
                                    Volume& out_volume) {
    if (!isExtensionSupported(path)) {
        return fail(vne::io::ErrorCode::eUnsupportedFormat,
                    "TarSliceVolumeLoader: expected tar-slice archive (.tar or .tar.gz/.tgz, not gzip-flat .bin-gz)");
    }

    TarArchive archive;
    if (const vne::io::Status st = readTarArchive(path, archive); !st.ok()) {
        return fail(st.code, "TarSliceVolumeLoader: " + st.message);
    }

    TarSliceVolumeLayout layout = layout_in;
    if (!layoutIsComplete(layout) && !detectFromIndex(archive, layout)) {
        return fail(vne::io::ErrorCode::eInvalidDimensions,
                    "TarSliceVolumeLoader: incomplete layout and no complete run of equally sized slices found");
    }

    const int bytes_per_voxel_i = bytesPerVoxel(layout.pixel_type);
    if (bytes_per_voxel_i <= 0) {
        return fail(vne::io::ErrorCode::eInvalidPixelType, "TarSliceVolumeLoader: unsupported pixel type");
    }
    const auto bytes_per_voxel = static_cast<std::size_t>(bytes_per_voxel_i);
    std::uint64_t total_bytes = 0;
    if (!vne::io::volumeByteCount(layout.width, layout.height, layout.depth, bytes_per_voxel_i, total_bytes)
        || layout.first_slice_index < 0 || layout.first_slice_index > INT_MAX - layout.depth) {
        return fail(vne::io::ErrorCode::eInvalidDimensions, "TarSliceVolumeLoader: invalid or too large layout");
    }
    // Every slice is its own member, so a depth larger than the member count cannot be satisfied.
    if (static_cast<std::size_t>(layout.depth) > archive.index.size()) {
        return fail(vne::io::ErrorCode::eDataTruncated,
                    "TarSliceVolumeLoader: layout needs " + std::to_string(layout.depth)
                        + " slices but the archive has " + std::to_string(archive.index.size()) + " members");
    }
    const std::size_t slice_bytes =
        static_cast<std::size_t>(layout.width) * static_cast<std::size_t>(layout.height) * bytes_per_voxel;

    // Check every slice before allocating the volume. TarReader has already checked that each member's data lies
    // inside the archive.
    std::vector<const std::uint8_t*> slice_data(static_cast<std::size_t>(layout.depth));
    for (int z = 0; z < layout.depth; ++z) {
        const std::string member = sliceMemberName(layout, layout.first_slice_index + z);
        const auto it = archive.index.find(member);
        if (it == archive.index.end()) {
            return fail(vne::io::ErrorCode::eDataTruncated, "TarSliceVolumeLoader: missing slice '" + member + "'");
        }
        const TarEntry& entry = archive.entry(it->second);
        if (entry.size < slice_bytes) {
            return fail(vne::io::ErrorCode::eDataTruncated, "TarSliceVolumeLoader: slice '" + member + "' too small");
        }
        slice_data[static_cast<std::size_t>(z)] = archive.reader.entryBytes(entry).data();
    }

    std::size_t volume_bytes = 0;
    if (!vne::io::toSizeT(total_bytes, volume_bytes)) {
        return fail(vne::io::ErrorCode::eInvalidDimensions, "TarSliceVolumeLoader: invalid or too large layout");
    }
    std::vector<std::uint8_t> volume_data(volume_bytes);
    for (std::size_t z = 0; z < slice_data.size(); ++z) {
        std::uint8_t* dst = volume_data.data() + z * slice_bytes;
        std::memcpy(dst, slice_data[z], slice_bytes);
        if (layout.big_endian && bytes_per_voxel > 1U) {
            for (std::size_t i = 0; i < slice_bytes; i += bytes_per_voxel) {
                vne::io::binaryio::byteSwapInPlace(dst + i, bytes_per_voxel_i);
            }
        }
    }

    out_volume.dims[0] = layout.width;
    out_volume.dims[1] = layout.height;
    out_volume.dims[2] = layout.depth;
    out_volume.spacing[0] = layout.spacing[0];
    out_volume.spacing[1] = layout.spacing[1];
    out_volume.spacing[2] = layout.spacing[2];
    out_volume.pixel_type = layout.pixel_type;
    out_volume.components = 1;
    out_volume.data = std::move(volume_data);
    if (std::string reason; !out_volume.isMetadataValid(&reason)) {
        out_volume = Volume{};
        return fail(vne::io::ErrorCode::eInvalidArgument, "TarSliceVolumeLoader: unusable layout: " + reason);
    }

    VNE_LOG_DEBUG << "TarSliceVolumeLoader: loaded " << layout.width << "x" << layout.height << "x" << layout.depth
                  << " from '" << path << "'";
    return true;
}

bool TarSliceVolumeReader::fail(vne::io::ErrorCode code, std::string message) {
    last_error_ = std::move(message);
    last_error_code_ = code;
    VNE_LOG_DEBUG << last_error_;
    return false;
}

}  // namespace vne::io::volume
