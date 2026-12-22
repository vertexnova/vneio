/* ---------------------------------------------------------------------
 * Copyright (c) 2026 Ajeet Singh Yadav. All rights reserved.
 * Licensed under the Apache License, Version 2.0 (the "License")
 *
 * Author:    Ajeet Singh Yadav
 * Created:   November 2026
 *
 * Autodoc:   yes
 * ---------------------------------------------------------------------- */

/**
 * @file mesh_test.cpp
 * @brief The Mesh value type.
 */

#include "test_support.h"
#include "vertexnova/io/mesh/mesh.h"


#include <gtest/gtest.h>

using namespace vne::io::mesh;

TEST(MeshTest, DefaultIsEmpty) {
    Mesh mesh;
    EXPECT_TRUE(mesh.isEmpty());
    EXPECT_EQ(mesh.getVertexCount(), 0u);
    EXPECT_EQ(mesh.getIndexCount(), 0u);
    EXPECT_EQ(mesh.getSubmeshCount(), 0u);
    EXPECT_EQ(mesh.getMaterialCount(), 0u);
    EXPECT_TRUE(mesh.vertices.empty());
    EXPECT_TRUE(mesh.indices.empty());
    EXPECT_TRUE(mesh.parts.empty());
    EXPECT_TRUE(mesh.materials.empty());
}
