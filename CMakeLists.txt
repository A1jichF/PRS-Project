cmake_minimum_required(VERSION 3.20)
project(PRSErosion LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(PRS_BUILD_APPS  "Build the erosion_cli program" ON)
option(PRS_BUILD_TESTS "Build the tests"               ON)
option(PRS_ENABLE_OPENMP "Build with OpenMP (paralelne verzije kernela)" ON)

# MinGW (MSYS2): statički linkujemo C++ runtime. Inače .exe zavisi od
# libstdc++-6.dll, a ako je na PATH-u prije MSYS2 neka druga verzija te DLL
# (npr. iz Git for Windows), program se sruši odmah pri pokretanju.
if(MINGW)
    add_link_options(-static)
endif()

# ── Biblioteka simulacije (bez ikakve zavisnosti od grafike) ────────────────
add_library(erosion STATIC
    p1.src/Grid.cpp
    p1.src/Bedrock.cpp
    p1.src/TerrainGen.cpp
    p1.src/ImageIO.cpp
    p1.src/Diagnostics.cpp
    p1.src/KernelsSeq.cpp
    p1.src/KernelsOmp.cpp
    p1.src/Scenarios.cpp
    p1.src/Simulation.cpp
    p1.src/Parallel.cpp
    p1.src/Cpu.cpp
    p1.src/KernelsSimd.cpp
    p1.src/Landform.cpp
    p1.src/LandformSimd.cpp
)
target_include_directories(erosion PUBLIC p1.include)
target_compile_features(erosion PUBLIC cxx_std_20)

# ── OpenMP ──────────────────────────────────────────────────────────────────
# PUBLIC: i programi/testovi koji linkuju `erosion` dobiju -fopenmp i libgomp.
# Uz -static (MinGW, iznad) linkuje se libgomp.a, pa ni .exe ni prs_erosion.dll
# ne zavise od libgomp-1.dll (renderer i dalje dobija jedan DLL).
# Bez OpenMP-a (-DPRS_ENABLE_OPENMP=OFF) sve se prevodi i radi sekvencijalno.
if(PRS_ENABLE_OPENMP)
    find_package(OpenMP REQUIRED COMPONENTS CXX)
    if(MINGW)
        # Ne OpenMP::OpenMP_CXX: FindOpenMP tu stavlja punu putanju do
        # libgomp.dll.a, pa -static ne pomaže i .exe traži libgomp-1.dll.
        # S -fopenmp pri linkovanju GCC sam doda -lgomp, a uz -static uzme libgomp.a.
        target_compile_options(erosion PUBLIC -fopenmp)
        target_link_options(erosion PUBLIC -fopenmp)
    else()
        target_link_libraries(erosion PUBLIC OpenMP::OpenMP_CXX)
    endif()
    target_compile_definitions(erosion PUBLIC PRS_HAS_OPENMP=1)
    message(STATUS "OpenMP ${OpenMP_CXX_VERSION}: uključen")
else()
    message(STATUS "OpenMP: isključen (PRS_ENABLE_OPENMP=OFF)")
    # Bez -fopenmp GCC upozorava na svaki #pragma omp (-Wunknown-pragmas iz -Wall).
    if(NOT MSVC)
        target_compile_options(erosion PRIVATE -Wno-unknown-pragmas)
    endif()
endif()

# ── SIMD (AVX2) ─────────────────────────────────────────────────────────────
# Samo fajlovi iz PRS_AVX2_SOURCES se prevode s -mavx2; ostatak biblioteke
# ostaje običan x86-64 (SSE2). AVX2 kod se poziva tek kad cpu::avx2Available()
# potvrdi da ga procesor ima, pa DLL radi i na starijim procesorima.
#   -mavx2 bez -mfma: kompajler ne smije spojiti a*b+c u jednu FMA instrukciju
#     (drugačije zaokruživanje), pa SIMD ostaje bit-identičan sa seq.
#   -ffp-contract=off: isto, za svaki slučaj i kad se nekad doda -mfma/-march.
# SIMD fajlovi (i bez AVX2) dobijaju:
#   -fopenmp-simd: `#pragma omp simd` radi i uz PRS_ENABLE_OPENMP=OFF.
#   -fno-trapping-math: uz zadani -ftrapping-math GCC i množenje u jednoj grani
#     `c ? a*b : x` smatra mogućim FP izuzetkom, pa ga ne smije izračunati
#     unaprijed i petlja ostaje skalarna ("unsupported control flow"). Ne mijenja
#     nijednu vrijednost (nije -ffast-math: bez preraspoređivanja, NaN/inf/-0
#     ostaju), samo kaže da FP izuzeci ne prekidaju program (a ne prekidaju).
option(PRS_ENABLE_AVX2 "Build AVX2 kernels (runtime check, fallback to scalar)" ON)
set(PRS_SIMD_SOURCES p1.src/KernelsSimd.cpp p1.src/LandformSimd.cpp)
set(PRS_AVX2_SOURCES ${PRS_SIMD_SOURCES} p1.src/KernelsAvx2.cpp) # KernelsAvx2 samo uz AVX2
set(PRS_SIMD_FLAGS "")
if(NOT MSVC)
    set(PRS_SIMD_FLAGS "-fopenmp-simd;-fno-trapping-math")
    set_source_files_properties(${PRS_SIMD_SOURCES} PROPERTIES COMPILE_OPTIONS "${PRS_SIMD_FLAGS}")
endif()
if(PRS_ENABLE_AVX2 AND NOT MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|amd64")
    target_sources(erosion PRIVATE p1.src/KernelsAvx2.cpp)
    set_source_files_properties(${PRS_AVX2_SOURCES} PROPERTIES
        COMPILE_OPTIONS "${PRS_SIMD_FLAGS};-mavx2;-ffp-contract=off")
    target_compile_definitions(erosion PUBLIC PRS_HAS_AVX2=1)
    message(STATUS "AVX2: uključen (provjera procesora pri pokretanju)")
else()
    message(STATUS "AVX2: isključen")
endif()

if(MSVC)
    target_compile_options(erosion PRIVATE /W4 /permissive-)
else()
    target_compile_options(erosion PRIVATE -Wall -Wextra -Wpedantic)
    # std::sqrt bez postavljanja errno: inače GCC iza instrukcije sqrtss provjerava
    # negativan argument i poziva sqrtf da postavi errno. VTune je to pokazao kao
    # posebnu funkciju s 80 % pogrešno predviđenih grananja (p1.docs/lab2_stijena_DLL_VTune/VTune_sekvencijalna.md).
    # Rezultat je isti (sqrtss je tačno zaokružen po IEEE 754); errno ne koristimo.
    # Isto omogućava vektorizaciju petlji sa sqrt.
    target_compile_options(erosion PRIVATE -fno-math-errno)
endif()

# ── DLL s C interfejsom (p1.include/prs_erosion.h) ─────────────────────────────
# Ovo je ono što koristi renderer: jedan prs_erosion.dll + jedan header, bez
# naših izvornih fajlova u njihovom repozitoriju. Unutra je ista statička
# biblioteka `erosion`, pa su rezultati bit-identični (test_capi.cpp).
# C++ runtime je statički linkovan u DLL (add_link_options(-static) iznad),
# pa DLL ne zavisi od libstdc++-6.dll i sl.
option(PRS_BUILD_DLL "Build prs_erosion.dll (C API)" ON)
if(PRS_BUILD_DLL)
    add_library(prs_erosion SHARED p1.src/ErosionApi.cpp)
    target_link_libraries(prs_erosion PRIVATE erosion)
    target_include_directories(prs_erosion PUBLIC p1.include)
    target_compile_definitions(prs_erosion PRIVATE PRS_EROSION_BUILDING_DLL)
    # prs_erosion.dll umjesto libprs_erosion.dll
    set_target_properties(prs_erosion PROPERTIES
        PREFIX ""
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    if(MINGW)
        # .def fajl s listom izvezenih funkcija: iz njega se MSVC-ov lib.exe
        # može napraviti prs_erosion.lib, ako engine nekad bude gradio MSVC.
        target_link_options(prs_erosion PRIVATE
            "-Wl,--output-def,${CMAKE_CURRENT_BINARY_DIR}/prs_erosion.def")
    endif()
    if(MSVC)
        target_compile_options(prs_erosion PRIVATE /W4 /permissive-)
    else()
        target_compile_options(prs_erosion PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    # `cmake --install build --prefix <folder>` pravi paket za renderer:
    #   include/prs_erosion.h, bin/prs_erosion.dll, lib/(import lib, .def)
    include(GNUInstallDirs)
    install(TARGETS prs_erosion
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES p1.include/prs_erosion.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    if(MINGW)
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/prs_erosion.def"
            DESTINATION ${CMAKE_INSTALL_LIBDIR})
    endif()
endif()

# ── Drugi dio: GPU verzija simulacije (OpenGL 4.3 compute shaderi) ─────────
# Bez vanjskih biblioteka: kontekst preko WGL, funkcije preko wglGetProcAddress
# (p2.src/GlFunctions.*), zaglavlja GL/glcorearb.h i GL/wglext.h iz MSYS2.
# Linkuje se samo sa sistemskim opengl32/gdi32/user32, pa gpu_bench.exe radi na
# svakom Windows računaru s drajverom grafičke (bez ikakvih DLL-ova uz njega).
option(PRS_BUILD_GPU "Build the GPU (OpenGL compute) version, p2.*" ON)
if(PRS_BUILD_GPU AND WIN32)
    add_library(erosion_gpu STATIC
        p2.src/GlFunctions.cpp
        p2.src/GlContext.cpp
        p2.src/GpuSimulation.cpp
    )
    target_include_directories(erosion_gpu PUBLIC p2.include PRIVATE p2.src p1.src)
    target_link_libraries(erosion_gpu PUBLIC erosion opengl32 gdi32 user32)
    if(MSVC)
        target_compile_options(erosion_gpu PRIVATE /W4 /permissive-)
    else()
        target_compile_options(erosion_gpu PRIVATE -Wall -Wextra -Wpedantic -fno-math-errno)
    endif()

    if(PRS_BUILD_APPS)
        add_executable(gpu_bench p2.apps/gpu_bench/main.cpp)
        target_link_libraries(gpu_bench PRIVATE erosion_gpu)
        if(NOT MSVC)
            target_compile_options(gpu_bench PRIVATE -Wall -Wextra -Wpedantic)
        endif()
    endif()

    if(PRS_BUILD_TESTS)
        enable_testing()
        add_executable(erosion_gpu_tests p1.tests/test_main.cpp p2.tests/test_gpu.cpp)
        target_include_directories(erosion_gpu_tests PRIVATE p1.tests)
        target_link_libraries(erosion_gpu_tests PRIVATE erosion_gpu)
        add_test(NAME erosion_gpu_tests COMMAND erosion_gpu_tests)
    endif()
    message(STATUS "GPU (OpenGL compute): uključen")
endif()

# ── Programi ────────────────────────────────────────────────────────────────
if(PRS_BUILD_APPS)
    add_executable(erosion_cli p1.apps/erosion_cli/main.cpp)
    target_link_libraries(erosion_cli PRIVATE erosion)

    # Granice mašine za OpenMP (računanje, RAM, cijena regije/barijere).
    if(PRS_ENABLE_OPENMP)
        add_executable(micro_limits p1.bench/micro_limits.cpp)
        target_link_libraries(micro_limits PRIVATE erosion) # samo zbog -fopenmp / libgomp
        if(NOT MSVC)
            target_compile_options(micro_limits PRIVATE -fno-math-errno)
        endif()
    endif()

    # Generator terena: skalarno prema SIMD po dijelovima ćelije (LandformCell.h),
    # s istim zastavicama kao LandformSimd.cpp.
    if(NOT MSVC)
        add_executable(landform_micro p1.bench/landform_micro.cpp)
        target_compile_options(landform_micro PRIVATE -fno-math-errno ${PRS_SIMD_FLAGS})
        if(PRS_ENABLE_AVX2 AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64|amd64")
            target_compile_options(landform_micro PRIVATE -mavx2 -ffp-contract=off)
        endif()
    endif()
endif()

# ── Testovi ─────────────────────────────────────────────────────────────────
if(PRS_BUILD_TESTS)
    enable_testing()
    add_executable(erosion_tests p1.tests/test_main.cpp p1.tests/test_step1.cpp p1.tests/test_step2_water.cpp p1.tests/test_step4_erosion.cpp
                                 p1.tests/test_step5_transport.cpp
                                 p1.tests/test_step6_evaporation.cpp
                                 p1.tests/test_golden.cpp
                                 p1.tests/test_bedrock.cpp
                                 p1.tests/test_river.cpp
                                 p1.tests/test_parallel.cpp
                                 p1.tests/test_omp.cpp
                                 p1.tests/test_thermal.cpp
                                 p1.tests/test_simd.cpp
                                 p1.tests/test_landform.cpp)
    target_link_libraries(erosion_tests PRIVATE erosion)
    if(PRS_BUILD_DLL)
        # C API testovi idu kroz pravi DLL (ne kroz statičku biblioteku).
        target_sources(erosion_tests PRIVATE p1.tests/test_capi.cpp)
        target_link_libraries(erosion_tests PRIVATE prs_erosion)
    endif()
    add_test(NAME erosion_tests COMMAND erosion_tests)
endif()
