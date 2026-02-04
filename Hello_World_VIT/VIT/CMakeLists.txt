# SPDX-License-Identifier: Apache-2.0

# VIT/CMakeLists.txt
add_library(VITlib STATIC IMPORTED GLOBAL)
set_target_properties(VITlib PROPERTIES IMPORTED_LOCATION ${CMAKE_CURRENT_LIST_DIR}/libVIT_CM33_RW61X_v04_10_00.a)
