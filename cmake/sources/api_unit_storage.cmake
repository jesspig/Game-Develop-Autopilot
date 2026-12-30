# ====================================================================
# API 基座 — 单元与边界测试存储源清单（变量 GDA_UNIT_STORAGE_SOURCES）
#
# 由并行子任务分支「API 存储」独占维护：新增测试编译单元只登记到本文件，
# 不改 tests/CMakeLists.txt，避免多分支归并冲突。
# 路径为绝对路径（引用自仓库根）。
# ====================================================================

set(GDA_UNIT_STORAGE_SOURCES
    ${CMAKE_SOURCE_DIR}/src/core/storage/storage_paths.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/storage_layout_test.cpp)
