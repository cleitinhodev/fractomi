cmake_minimum_required(VERSION 3.21)
project(Fractomi VERSION 1.6.0 DESCRIPTION "Fractomi - corte e preparo de modelos 3D para impressao" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(R3D_BUILD_APP "Build the Qt application" ON)
option(R3D_BUILD_TESTS "Build geometry tests" ON)
option(R3D_PAR "Use TBB parallel backend in Manifold" ON)

# ---------------- Manifold ----------------
set(MANIFOLD_TEST OFF CACHE BOOL "" FORCE)
set(MANIFOLD_CROSS_SECTION OFF CACHE BOOL "" FORCE)
set(MANIFOLD_CBIND OFF CACHE BOOL "" FORCE)
set(MANIFOLD_PYBIND OFF CACHE BOOL "" FORCE)
set(MANIFOLD_JSBIND OFF CACHE BOOL "" FORCE)
set(MANIFOLD_EXPORT OFF CACHE BOOL "" FORCE)
set(MANIFOLD_STRICT OFF CACHE BOOL "" FORCE)
set(MANIFOLD_PAR ${R3D_PAR} CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/manifold EXCLUDE_FROM_ALL)

set(GLM_INCLUDE ${CMAKE_SOURCE_DIR}/third_party/glm)

# ---------------- núcleo ----------------
add_library(r3dcore STATIC
  src/core/Mesh.cpp src/core/MeshOps.cpp src/core/Repair.cpp src/core/Bvh.cpp src/core/Prims.cpp
  src/core/Bool.cpp src/core/SurfaceCut.cpp src/core/Cuts.cpp src/core/Connectors.cpp
  src/core/Subdivide.cpp src/core/Sculpt.cpp src/core/IO.cpp src/core/Sample.cpp
  src/core/FileNames.cpp src/core/Project.cpp
  src/core/Shapes.cpp src/core/EditMesh.cpp src/core/Cleanup.cpp src/core/LoopCut.cpp
  third_party/miniz/miniz.c third_party/ufbx/ufbx.c)
target_include_directories(r3dcore PUBLIC src third_party ${GLM_INCLUDE} PRIVATE third_party/miniz third_party/ufbx)
target_compile_definitions(r3dcore PUBLIC GLM_FORCE_XYZW_ONLY GLM_ENABLE_EXPERIMENTAL)
target_link_libraries(r3dcore PUBLIC manifold)
find_package(Threads REQUIRED)
target_link_libraries(r3dcore PUBLIC Threads::Threads)
if(MINGW)
  target_link_options(r3dcore PUBLIC -static-libgcc -static-libstdc++)
endif()

if(R3D_BUILD_TESTS)
  add_executable(r3dtests tests/test_core.cpp)
  target_link_libraries(r3dtests PRIVATE r3dcore)
endif()

if(R3D_BUILD_APP)
  find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Svg Concurrent)
  set(CMAKE_AUTOMOC ON)
  set(CMAKE_AUTORCC ON)
  file(GLOB APP_SRC src/app/*.cpp src/app/*.h)
  list(APPEND APP_SRC resources/fractomi.qrc resources/help.qrc)
  if(WIN32)
    configure_file(resources/fractomi.rc.in ${CMAKE_BINARY_DIR}/fractomi.rc @ONLY)
    list(APPEND APP_SRC ${CMAKE_BINARY_DIR}/fractomi.rc)
    # o .ico não é rastreado pelo compilador de recursos: recompila o .rc quando o ícone muda
    set_source_files_properties(${CMAKE_BINARY_DIR}/fractomi.rc PROPERTIES
      OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/resources/icon/fractomi.ico)
  endif()
  add_executable(Fractomi WIN32 ${APP_SRC})
  target_compile_definitions(Fractomi PRIVATE FRACTOMI_VERSION="${PROJECT_VERSION}")
  target_link_libraries(Fractomi PRIVATE r3dcore Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Svg Qt6::Concurrent)
  if(NOT WIN32)
    find_package(OpenGL REQUIRED)
    target_link_libraries(Fractomi PRIVATE OpenGL::GL)
  else()
    target_link_libraries(Fractomi PRIVATE opengl32)
  endif()
endif()

if(R3D_BUILD_APP AND UNIX AND NOT APPLE)
  include(GNUInstallDirs)
  install(TARGETS Fractomi RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES resources/linux/fractomi.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  foreach(sz 16 24 32 48 64 128 256 512)
    install(FILES resources/icon/fractomi-${sz}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${sz}x${sz}/apps RENAME fractomi.png)
  endforeach()
endif()
