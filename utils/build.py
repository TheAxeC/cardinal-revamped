#!/usr/bin/env python3

import os
import subprocess
from argparse import ArgumentParser, ArgumentError, _AppendAction, RawDescriptionHelpFormatter

from scripts import metrics
from scripts import crd_to_c_string
from scripts import benchmark
from scripts import test
from scripts import generate_amalgamation

MAIN_DIR = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))

BIN_DIR = os.path.join(MAIN_DIR, "bin")
CONFIGS = ["debug", "release", "dist"]
CONFIG_MAP = {"debug": "Debug", "release": "Release", "dist": "Dist"}
TOOLS_PROJECTS = ["cardinal_test", "wren_test"]

# CMake specific
CMAKE_DIR = os.path.join(MAIN_DIR, "utils", "build", "cmake")
BUILD_DIR = os.path.join(MAIN_DIR, "build")

# Premake specific
PREMAKE_EXE = os.path.join(MAIN_DIR, "utils", "build", "premake", "premake5.exe" if os.name == 'nt' else "premake5")
PREMAKE_SCRIPT = os.path.join(MAIN_DIR, "utils", "build", "premake", "premake5.lua")
MAKE_DIR = os.path.join(MAIN_DIR, "build", "premake")
PREMAKE_ACTIONS = ["vs2019", "vs2017", "vs2015", "vs2013", "vs2012", "vs2010", "xcode4", "codelite", "codeblocks", "gmake", "gmake2", "gmake2-cpp14", "gmake2-cpp17", "gmake2-cpp20", "gmake2-cpplatest"]
MAKE_TARGETS = ["cardinal", "wren", "cardinal_test", "wren_test", "all"]
STD_CRD = os.path.join(MAIN_DIR, "src", "cardinal", "core", "core_source.crd")
STD_CPP = os.path.join(MAIN_DIR, "src", "cardinal", "core", "core_source.inc")

ALL_TARGETS = [
    # Core libraries
    ("cardinal",       "Static Lib",  "Core library project"),
    ("wren",           "Static Lib",  "Wren VM core library"),
    # Test applications
    ("cardinal_test",  "Console App", "Test application linking 'cardinal'"),
    ("wren_test",      "Console App", "Test application for Wren"),
    # Utility build steps
    ("generate_core_header",    "Utility", "Generates core_source.inc from core_source.crd"),
    ("generate_amalgamation",   "Utility", "Generates a single-header amalgamation"),
    # Executable tools
    ("benchmark",              "Utility",     "Runs the benchmark suite"),
    ("benchmark_baseline",     "Utility",     "Generates a baseline for the benchmark suite"),
    ("test",                   "Utility",     "Runs the test suite"),
    # Development / analysis utilities
    ("metrics",                 "Utility",     "Prints code metrics (e.g. line count, TODOs)"),
    ("todos",                   "Utility",     "Lists all TODO comments in the codebase"),
    # Optional
    ("clean",                   "Utility",     "Cleans all build artifacts")
]

USAGE = """
This script automates building, testing, benchmarking, and utility operations 
for the Cardinal and Wren projects using a modern CMake + Ninja workflow.

It also supports a legacy Premake + Make build system.

Note: The legacy system is provided for compatibility and platform-specific
project generation (e.g., Visual Studio or Xcode).

────────────────────────────────────────────────────────────────────────────
BASIC USAGE:

  # Configure and build using CMake (default config: dist)
  ./build.py --build

  # Build a specific target (e.g. only the 'cardinal' library)
  ./build.py --build --target cardinal

  # Run the test suite
  ./build.py --test

  # Run benchmarks and generate HTML report
  ./build.py --benchmark --html

  # Run a binary with arguments
  ./build.py --run cardinal_test arg1 arg2

  # Clean the CMake build artifacts
  ./build.py --clean

────────────────────────────────────────────────────────────────────────────
CONFIGURATIONS:
  Use --config to select a build configuration (default: dist)

    - debug     → Debug symbols, no optimization
    - release   → Optimized build with debug symbols
    - dist      → Fully optimized build for distribution

────────────────────────────────────────────────────────────────────────────
AVAILABLE TARGETS:

| Target Name            | Type        | Description                                    |
|------------------------|-------------|------------------------------------------------|
""" + "\n".join([f"| {name:<22} | {kind:<11} | {desc:<46} |" for name, kind, desc in ALL_TARGETS]) + """
|------------------------|-------------|------------------------------------------------|

"""

def run(cmd, help=""):
    print(f"==> Running: {help}")
    result = subprocess.run(cmd)
    if result.returncode != 0:
        print(f"=> Command failed with return code {result.returncode}")
    return result.returncode == 0

def configure_cmake(config):
    build_dir = os.path.join(BUILD_DIR, config.lower())
    os.makedirs(build_dir, exist_ok=True)
    return run(["cmake", "-S", CMAKE_DIR, "-B", build_dir, f"-DCMAKE_BUILD_TYPE={config}"], f"cmake configure [{config}]")

def build_cmake(config, target=None):
    build_dir = os.path.join(BUILD_DIR, config.lower())
    cmd = ["cmake", "--build", build_dir]
    if target: 
        if target not in [t[0] for t in ALL_TARGETS]:
            print(f"=> Invalid target: '{target}'. Valid options are: {[t[0] for t in ALL_TARGETS]}")
        else:
            cmd += ["--target", target]
    return run(cmd, f"cmake build [{target if target else 'all'}]")

def clean(config):
    if config.use_premake:
        run(["make", "-C", MAKE_DIR, "clean"], "make clean")
    else:
        build_dir = os.path.join(BUILD_DIR, config.lower())
        run(["cmake", "--build", build_dir, "--target", "clean"], "cmake clean")

def generate_core_header():
    if os.path.getmtime(STD_CPP) < os.path.getmtime(STD_CRD):
        print("=> Core source file is newer than the generated header. Regenerating...")
        crd_to_c_string.convert(STD_CPP, STD_CRD)

def run_premake(actions):
    success = True
    if not os.path.isfile(PREMAKE_EXE):
        print(f"=> Premake executable not found: {PREMAKE_EXE}")
        return False
    if not os.path.isfile(PREMAKE_SCRIPT):
        print(f"=> Premake script not found: {PREMAKE_SCRIPT}")
        return False
    for action in actions:
        if action not in PREMAKE_ACTIONS:
            print(f"=> Invalid premake action: {action}. Valid options are: {PREMAKE_ACTIONS}")
            continue
        success = success and run([PREMAKE_EXE, action, f"--file={PREMAKE_SCRIPT}"], f"premake [{action}]")
    return success

def build_make(configs, targets):
    success = True
    for config in configs:
        if config not in CONFIGS:
            print(f"=> Invalid make config: {config}. Valid options are: {CONFIGS}")
            continue
        for target in targets:
            if target not in MAKE_TARGETS:
                print(f"=> Invalid make target: {target}. Valid options are: {MAKE_TARGETS}")
                continue
            success = success and run(["make", "-C", MAKE_DIR, target, f"config={config}"], f"make [{config}] [{target}]")
    return success

def run_project(name, config, args):
    if name not in TOOLS_PROJECTS:
        print(f"=> Invalid project: '{name}'. Valid options are: {TOOLS_PROJECTS}")
        return
    suffix = {"Debug": "-d", "Release": "-r", "Dist": ""}.get(config, "")
    exe = name + suffix + (".exe" if os.name == 'nt' else "")
    exe_path = os.path.join(BIN_DIR, exe)
    if not os.path.isfile(exe_path):
        print(f"=> Executable not found: {exe_path}")
        return
    run([exe_path] + args, f"run {exe} with args: {' '.join(args)}")

def test_and_benchmark(config):
    if config.test or config.baseline or config.benchmark:
        if config.use_premake:
            running = run_premake(config.action)
            generate_core_header()
            if running: build_make(["dist"], ["wren_test"])
            if running: running = build_make(["dist"], ["cardinal_test"])
        else:
            running = configure_cmake("Dist")
            if running: build_cmake("Dist", "wren_test")
            if running: running = build_cmake("Dist", "cardinal_test")
        if not running:
            print("=> Build (testing) failed. Exiting...")
            return
    if config.test: test.main()
    if config.baseline: benchmark.main_benchmark(baseline=True)
    if config.benchmark: benchmark.main_benchmark(benchmarks=config.type, languages=config.language, graph=config.graph, output_html=config.html)

def main(config):
    """
    Main function to build the project based on the given configuration.
    """
    try:
        build_cfg = CONFIG_MAP.get(config.config, "Dist")
        success = True
        if config.cloc: metrics.printMetrics()
        if config.todo: metrics.printTodos()
        if config.use_premake:
            if config.premake: success = run_premake(config.action)
            if config.make: 
                generate_core_header()
                if success: success = build_make([build_cfg], config.make)
        elif config.build or config.target:
            success = configure_cmake(build_cfg)
            if success: success = build_cmake(build_cfg, config.target)
        if not success:
            print("=> Build failed. Exiting...")
            return
        if config.run:
            run_project(config.run[0][0], build_cfg, config.run[0][1:] if len(config.run[0]) > 1 else [])
        if config.clean: clean(config)
        if config.convert: crd_to_c_string.convert(config.convert[1], config.convert[0])
        if config.amalgamation: generate_amalgamation.generate(config.amalgamation)
        test_and_benchmark(config)
    except KeyboardInterrupt:
        print("\n=> Interrupted by user\n=> Exiting...")

class LimitedAppend(_AppendAction):
    def __call__(self, parser, namespace, values, option_string=None):
        if not (1 <= len(values) <= 2):
            raise ArgumentError(self, "%s takes 1 to 2 values, %d given" % (option_string, len(values)))
        super().__call__(parser, namespace, values, option_string)

def make_wide(formatter, w=120, h=30):
    """Return a wider HelpFormatter, if possible."""
    try:
        # https://stackoverflow.com/a/5464440
        # beware: "Only the name of this class is considered a public API."
        kwargs = {'width': w, 'max_help_position': h}
        formatter(None, **kwargs)
        return lambda prog: formatter(prog, **kwargs)
    except TypeError:
        return formatter

def interface():
    parser = ArgumentParser(prog='Builder', description=USAGE, formatter_class=make_wide(RawDescriptionHelpFormatter))
    parser._optionals.title = "BUILD AND RUN OPTIONS"
    parser.add_argument('-b', '--build', action='store_true', help='Run CMake configure and build.')
    parser.add_argument('--target', metavar='target', default=None, help='Build a specific CMake target.')
    parser.add_argument('--run', nargs='+', metavar=('project', 'args'), action=LimitedAppend, help='Run a project binary. Possible values are: ' + str(TOOLS_PROJECTS) + '.')
    parser.add_argument('--config', default="dist", choices=CONFIGS, help='Build configuration. (debug, release, dist).')

    group = parser.add_argument_group('UTILITY COMMANDS', 'Options to run utilities')
    group.add_argument('--cloc', action='store_true', help='Count lines of code and print summary.')
    group.add_argument('--todo', action='store_true', help='List all TODO comments in the codebase.')
    group.add_argument('--convert', nargs=2, metavar=('<input>', '<output>'), help='Convert a Cardinal library to a C string literal.')
    group.add_argument('--amalgamation', nargs='?', default=False, const=True, metavar='output', help='Generate an amalgamation/single-header version of the Cardinal source code.')
    parser.add_argument('--clean', action='store_true', help='Clean build artifacts (CMake or Make-based).')

    group = parser.add_argument_group('TEST & BENCHMARK OPTIONS', 'Options to run the tests or benchmark')
    group.add_argument('--test', action='store_true', help='Run tests.')
    group.add_argument('--benchmark', action='store_true', help='Run the benchmark.')
    group.add_argument('--html', action='store_true', help='Output the benchmark results to an HTML file.')
    group.add_argument('--baseline', action='store_true', help='Generate a baseline file.')
    group.add_argument('--graph', action='store_true', help='Display the benchmark results as a graph.')
    group.add_argument('--language', action="append", metavar='<lang>', help='Which language(s) to run benchmarks for')
    group.add_argument('--type', nargs='?', default="all", metavar='name', help='Which specific benchmark(s) to run. Default is \'all\'.')

    group = parser.add_argument_group('LEGACY BUILD SYSTEM (PREMAKE + MAKE)', 'Options to run the legacy build system')
    group.add_argument('--use-premake', action='store_true', help='Use Premake + Make instead of CMake.')
    group.add_argument('--premake', action='store_true', help='Run Premake to generate Makefiles/projects.')
    group.add_argument('--action', nargs='+', metavar=('<a1>','a2'), default=["gmake2"], help='Premake action(s) to run. Default is \'gmake2\'. Possible values are: ' + str(PREMAKE_ACTIONS) + '.')
    group.add_argument('--make', nargs='+', metavar=('<t1>','t2'), default=None, help='Make target(s) to build. Default is \'all\'. Possible values are: ' + str(MAKE_TARGETS) + '.')
    main(parser.parse_args())

if __name__ == '__main__':
    interface()