#!/usr/bin/env bash
#
# mayhem/build.sh — build polyscope (headless openGL_mock backend) + its fuzz harnesses + its
# googletest suite. Runs in the commit image as `mayhem` in /mayhem; re-runnable and offline
# (googletest comes prebuilt from /opt/toolchains/deps/googletest-1.15.2, git submodules are in-tree).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${GTEST_ROOT:=/opt/toolchains/deps/googletest-1.15.2}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
if [ ! -f deps/imgui/imgui/imgui.h ] || [ ! -f deps/glm/glm/glm.hpp ] || [ ! -f deps/happly/happly.h ]; then
  echo "build.sh: git submodules missing (check out with --recurse-submodules)" >&2
  exit 1
fi

# With the GLFW and EGL backends off, deps/imgui/CMakeLists.txt does not export the implot/ImGuizmo
# include dirs, so pass them explicitly (no upstream edit).
EXTRA_INC="-I$SRC/deps/imgui/implot -I$SRC/deps/imgui/ImGuizmo"
CMAKE_COMMON=(-DCMAKE_BUILD_TYPE=Release
  -DPOLYSCOPE_BACKEND_OPENGL3_GLFW=OFF -DPOLYSCOPE_BACKEND_OPENGL3_EGL=OFF -DPOLYSCOPE_BACKEND_OPENGL_MOCK=ON
  -DCMAKE_C_FLAGS_RELEASE= -DCMAKE_CXX_FLAGS_RELEASE=)

# 1) The library itself, sanitized + coverage-instrumented (build/ is gitignored upstream).
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link $EXTRA_INC"
cmake -S "$SRC" -B "$SRC/build/mayhem-fuzz" "${CMAKE_COMMON[@]}" \
  -DCMAKE_C_FLAGS="$FUZZ_FLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_FLAGS"
cmake --build "$SRC/build/mayhem-fuzz" -j"$MAYHEM_JOBS"

B="$SRC/build/mayhem-fuzz"
LIBS=("$B/src/libpolyscope.a" "$B/deps/imgui/libimgui.a" "$B/deps/stb/libstb.a")
[ -f "$B/deps/glm/glm/libglm.a" ] && LIBS+=("$B/deps/glm/glm/libglm.a")
INC=(-I"$SRC/include" -I"$SRC/deps/glm" -I"$SRC/deps/imgui/imgui" -I"$SRC/deps/imgui/implot"
  -I"$SRC/deps/imgui/ImGuizmo" -I"$SRC/deps/json/include" -I"$SRC/deps/happly" -I"$SRC/examples/demo-app"
  -I"$SRC/mayhem/harnesses" -DGLM_ENABLE_EXPERIMENTAL)
HFLAGS="-std=c++17 $SANITIZER_FLAGS $DEBUG_FLAGS -O1"

OBJ="$SRC/build/mayhem-obj"
mkdir -p "$OBJ"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OBJ/lsan_off.o"
# demo-app loaders: instrumented like the library (they are the code under test for fuzz_mesh_file)
for f in surface_mesh_io simple_dot_mesh_parser; do
  $CXX $HFLAGS -fsanitize=fuzzer-no-link "${INC[@]}" -c "$SRC/examples/demo-app/$f.cpp" -o "$OBJ/$f.o"
done

for h in fuzz_surface_mesh fuzz_view_json fuzz_volume_mesh fuzz_curve_point fuzz_volume_grid fuzz_image_load fuzz_mesh_file; do
  extra=()
  [ "$h" = fuzz_mesh_file ] && extra=("$OBJ/surface_mesh_io.o" "$OBJ/simple_dot_mesh_parser.o")
  $CXX $HFLAGS -fsanitize=fuzzer-no-link "${INC[@]}" -c "$SRC/mayhem/harnesses/$h.cpp" -o "$OBJ/$h.o"
  $CXX $HFLAGS $LIB_FUZZING_ENGINE "$OBJ/$h.o" "${extra[@]}" "$OBJ/lsan_off.o" "${LIBS[@]}" -lpthread -ldl -o "$SRC/$h"
  $CXX $HFLAGS "$OBJ/standalone_main.o" "$OBJ/$h.o" "${extra[@]}" "$OBJ/lsan_off.o" "${LIBS[@]}" -lpthread -ldl \
    -o "$SRC/$h-standalone"
done

# 2) The upstream googletest suite (test/src), against a separate library build with normal flags.
#    test/CMakeLists.txt downloads googletest at configure time, so compile its sources directly
#    against the prebuilt in-image googletest instead.
T="$SRC/build/mayhem-test"
cmake -S "$SRC" -B "$T" "${CMAKE_COMMON[@]}" \
  -DCMAKE_C_FLAGS="-O1 $COVERAGE_FLAGS $EXTRA_INC" -DCMAKE_CXX_FLAGS="-O1 $COVERAGE_FLAGS $EXTRA_INC -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS"
cmake --build "$T" -j"$MAYHEM_JOBS"
TLIBS=("$T/src/libpolyscope.a" "$T/deps/imgui/libimgui.a" "$T/deps/stb/libstb.a")
[ -f "$T/deps/glm/glm/libglm.a" ] && TLIBS+=("$T/deps/glm/glm/libglm.a")
mkdir -p "$T/testobj"
TINC=(-I"$SRC/test/include" -I"$GTEST_ROOT/include" "${INC[@]}")
for s in "$SRC"/test/src/*.cpp; do
  $CXX -std=c++17 -O1 $COVERAGE_FLAGS -Wno-everything -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS "${TINC[@]}" \
    -c "$s" -o "$T/testobj/$(basename "$s" .cpp).o" &
  while [ "$(jobs -rp | wc -l)" -ge "$MAYHEM_JOBS" ]; do wait -n; done
done
wait
$CXX -O1 $COVERAGE_FLAGS "$T"/testobj/*.o "${TLIBS[@]}" "$GTEST_ROOT/lib/libgtest.a" -lpthread -ldl -o "$T/polyscope-test"
echo "build.sh: done"
