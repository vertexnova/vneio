/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   December 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file status_test.cpp
 * @brief Status and Result: construction, failure semantics, logging text.
 */

#include "test_support.h"

#include "vertexnova/io/common/status.h"

#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

using vne::io::ErrorCode;
using vne::io::Result;
using vne::io::Status;

TEST(Status, DefaultIsOk) {
    const Status s;
    EXPECT_TRUE(s.ok());
    EXPECT_TRUE(static_cast<bool>(s));
    EXPECT_EQ(s.toString(), "ok");
}

TEST(Status, MakeKeepsAllFields) {
    const Status s = Status::create(ErrorCode::eFileNotFound, "missing", "a/b.png", "ImageLoader");
    EXPECT_FALSE(s.ok());
    EXPECT_EQ(s.code, ErrorCode::eFileNotFound);
    EXPECT_EQ(s.message, "missing");
    EXPECT_EQ(s.path, "a/b.png");
    EXPECT_EQ(s.subsystem, "ImageLoader");
}

TEST(Status, ToStringNamesSubsystemMessagePathAndCode) {
    const Status s = Status::create(ErrorCode::eParseError, "bad header", "vol.nrrd", "NrrdLoader");
    EXPECT_EQ(s.toString(), "[NrrdLoader] bad header (vol.nrrd) [ParseError]");
}

TEST(Status, ToStringOmitsEmptyParts) {
    EXPECT_EQ(Status::create(ErrorCode::eUnknown, "boom").toString(), "boom [Unknown]");
    EXPECT_EQ(Status::create(ErrorCode::eDataCorrupt, "").toString(), "failed [DataCorrupt]");
}

TEST(Status, EveryErrorCodeHasADistinctName) {
    const std::vector<ErrorCode> codes = {
        ErrorCode::eOk,
        ErrorCode::eUnknown,
        ErrorCode::eInvalidArgument,
        ErrorCode::eNotImplemented,
        ErrorCode::eOutOfMemory,
        ErrorCode::eFileNotFound,
        ErrorCode::eFileOpenFailed,
        ErrorCode::eFileReadFailed,
        ErrorCode::eFileWriteFailed,
        ErrorCode::ePathInvalid,
        ErrorCode::eUnsupportedFormat,
        ErrorCode::eUnsupportedFeature,
        ErrorCode::eParseError,
        ErrorCode::eDataCorrupt,
        ErrorCode::eDataTruncated,
        ErrorCode::eInvalidDimensions,
        ErrorCode::eInvalidPixelType,
        ErrorCode::eThirdPartyError,
    };
    std::vector<std::string> names;
    for (const ErrorCode c : codes) {
        names.emplace_back(vne::io::errorCodeName(c));
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        for (std::size_t j = i + 1; j < names.size(); ++j) {
            EXPECT_NE(names[i], names[j]);
        }
    }
    EXPECT_STREQ(vne::io::errorCodeName(static_cast<ErrorCode>(-99)), "Unknown");
}

TEST(Status, FailureCodeNeverReturnsOk) {
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eOk), ErrorCode::eUnknown);
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eDataCorrupt), ErrorCode::eDataCorrupt);
}

TEST(Result, SuccessHoldsValue) {
    auto r = Result<std::vector<int>>::success({1, 2, 3});
    ASSERT_TRUE(r.ok());
    EXPECT_TRUE(static_cast<bool>(r));
    EXPECT_EQ(r->size(), 3U);
    EXPECT_EQ((*r)[1], 2);
    (*r).push_back(4);
    EXPECT_EQ(r.value.size(), 4U);
}

TEST(Result, FailureCarriesStatusAndDefaultValue) {
    const auto r = Result<int>::failure(Status::create(ErrorCode::eFileNotFound, "nope"));
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eFileNotFound);
    EXPECT_EQ(r.value, 0);
}

TEST(Result, FailureFromOkStatusStillFails) {
    // A caller that forwards a Status it never set must not produce something that reads as success.
    const auto r = Result<int>::failure(Status{});
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(r.status.code, ErrorCode::eUnknown);
}

TEST(Result, ConstAccessors) {
    const auto r = Result<std::string>::success("abc");
    EXPECT_EQ(*r, "abc");
    EXPECT_EQ(r->size(), 3U);
}

namespace {

/** No default constructor and not assignable: success() must still be able to hold it. */
struct Pinned {
    explicit Pinned(int v)
        : id(v) {}
    Pinned(Pinned&&) = default;
    Pinned& operator=(Pinned&&) = delete;
    const int id;
};

}  // namespace

TEST(Result, SuccessAcceptsPayloadWithoutDefaultConstructor) {
    static_assert(!std::is_default_constructible_v<Pinned>);
    auto r = Result<Pinned>::success(Pinned{42});
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r->id, 42);
    EXPECT_TRUE(r.status.ok());
}

TEST(Result, SuccessAcceptsConstPayload) {
    const auto r = Result<const std::string>::success("const payload");
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(*r, "const payload");
}

TEST(Result, SuccessMovesTheValueIn) {
    std::vector<int> big(1000, 7);
    const int* original = big.data();
    auto r = Result<std::vector<int>>::success(std::move(big));
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(r->data(), original);  // moved, not copied
}

TEST(Result, MoveOnlyPayloadsWork) {
    auto r = Result<std::unique_ptr<int>>::success(std::make_unique<int>(7));
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(**r, 7);
    auto moved = std::move(r);
    EXPECT_EQ(**moved, 7);
}

TEST(Status, FailureCodeNeverMeansSuccess) {
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eOk), ErrorCode::eUnknown);
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eFileNotFound), ErrorCode::eFileNotFound);
    EXPECT_EQ(vne::io::failureCode(ErrorCode::eUnknown), ErrorCode::eUnknown);
}
