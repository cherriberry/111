CMAKE_MINIMUM_REQUIRED(VERSION 3.18)
PROJECT(PA1 LANGUAGES CXX CUDA)

IF(NOT CMAKE_BUILD_TYPE)
    SET(CMAKE_BUILD_TYPE Release)
ENDIF()

ADD_SUBDIRECTORY(deps/vecmath)

SET(PA1_SOURCES
        src/image.cpp
        src/cuda_renderer.cpp
        src/cuda_renderer_kernel.cu
        src/main.cpp
        src/mesh.cpp
        src/renderer.cpp
        src/scene_parser.cpp)

SET(PA1_INCLUDES
        include/camera.hpp
        include/cuda_renderer.hpp
        include/cuda_renderer_data.hpp
        include/group.hpp
        include/hit.hpp
        include/image.hpp
        include/light.hpp
        include/material.hpp
        include/mesh.hpp
        include/object3d.hpp
        include/plane.hpp
        include/ray.hpp
        include/rectangle_light.hpp
        include/renderer.hpp
        include/scene_parser.hpp
        include/sphere.hpp
        include/transform.hpp
        include/triangle.hpp
        )

SET(CMAKE_CXX_STANDARD 11)
SET(CMAKE_CUDA_STANDARD 11)
IF(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    SET(CMAKE_CUDA_ARCHITECTURES 89)
ENDIF()

ADD_EXECUTABLE(${PROJECT_NAME} ${PA1_SOURCES} ${PA1_INCLUDES})
SET_SOURCE_FILES_PROPERTIES(src/cuda_renderer_kernel.cu PROPERTIES LANGUAGE CUDA)
TARGET_LINK_LIBRARIES(${PROJECT_NAME} vecmath)
TARGET_INCLUDE_DIRECTORIES(${PROJECT_NAME} PRIVATE include)

FIND_PACKAGE(OpenMP)
IF(OpenMP_CXX_FOUND)
    TARGET_LINK_LIBRARIES(${PROJECT_NAME} OpenMP::OpenMP_CXX)
ENDIF()
FIND_PACKAGE(PNG REQUIRED)
FIND_PACKAGE(JPEG REQUIRED)
TARGET_LINK_LIBRARIES(${PROJECT_NAME} PNG::PNG JPEG::JPEG)
