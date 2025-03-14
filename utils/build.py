#!/usr/bin/env python

import os
from subprocess import call
from argparse import ArgumentParser, _AppendAction, ArgumentError

from scripts import metrics
from scripts import crd_to_c_string
from scripts import benchmark
from scripts import test 
from scripts import generate_amalgamation

usage = """
This script is used to automate the process of building the project.\n
It is used to call premake and make, as well as compile the shaders and copy the assets to the game projects.\n
It is also used to copy the premake vendor files to the premake projects.\n
"""

def runPremake(action, config_file):
    """
    Run premake to generate project files.
    """
    print("Run premake...")
    for a in action:
        if a not in premake_actions:
            print("\tInvalid premake action: '" + a + "'. Possible values are: " + str(premake_actions) + ".")
            continue
        print("\tRunning premake action '" + a + "'...")
        print("=========================================")
        call([premake_exe, a, "--file=" + config_file])
        print("=========================================")

def runMake(config, make):
    """
    Run make to build the project.
    """
    print("Run make...")
    retcode = 0
    for c in config:
        if c not in make_config:
            print("\tInvalid configuration: '" + c + "'. Possible values are: " + str(make_config) + ".")
            continue
        print("\tConfiguration: '" + c + "'...")
        for m in make:
            print("\tRunning make command '" + m + "'...")
            if m in (make_build_groups + make_build):
                print("=========================================")
                retcode += call(["make", "-C", make_dir, m, "config=" + c])
                print("=========================================")
            else:
                print("\tInvalid make target: '" + m + "'. Possible values are: " + str(make + make_build_groups) + ".")
    return retcode
            
def cleanMake():
    """
    Clean the project (make clean)
    """
    print("Cleaning up...")
    print("=========================================")
    call(["make", "-C", make_dir, "clean"])
    print("=========================================")

def runProject(project, config, args):
    """
    Run a project
    """
    # Temporary fix for running the game projects
    if project not in tools_projects:
        print("Invalid project: '" + project + "'. Possible values are: " + str(tools_projects) + ".")
        return
    proj = project
    if os.name == 'nt': proj = proj + run_config[config] + ".exe"
    else: proj = "./" + proj + run_config[config]
    proj_dir = os.path.join(os.path.normpath("../bin/"), proj)
    print("Running project '" + project + "' with args '" + str(args) + "'...")
    print("=========================================")
    retcode = call([proj_dir, args])
    print("=========================================")
    if retcode != 0:
        print("Error running project '" + project + "' with return code '" + str(retcode) + "'.")
    print("=========================================")

def main(config):
    """
    Main function to build the project based on the given configuration.
    """
    try:
        retcode = 0
        if config.cloc: metrics.printMetrics()
        if config.todo: metrics.printTodos()
        if (config.premake or config.build): 
            if config.dev: runPremake(config.action, premake_dev_config)
            else: runPremake(config.action, premake_config)
        # Only run make for the gmake2 action
        if config.run_make or (config.build and "gmake2" in config.action):
            crd_to_c_string.convert(STD_CPP, STD_CRD)
            retcode = runMake(config.config, config.make)
        if retcode != 0:
            print("Quitting due to errors in the build process.")
            return
        if config.clean: cleanMake()
        if config.run: runProject(config.run[0][0], config.run_config, config.run[0][1] if len(config.run[0]) > 1 else "")
        if config.convert: crd_to_c_string.convert(config.convert[1], config.convert[0])
        if config.amalgamation: generate_amalgamation.generate(config.amalgamation)
        if config.test: test.main()
        if config.baseline: benchmark.main_benchmark(baseline=True)
        if config.benchmark: benchmark.main_benchmark(benchmarks=config.type, languages=config.language, graph=config.graph, output_html=config.html)
    except KeyboardInterrupt:
        print()
        print("Interrupted by user")
        print("Exiting...")
        return
    

class LimitedAppend(_AppendAction):
    def __call__(self, parser, namespace, values, option_string=None):
        if not (1 <= len(values) <= 2):
            raise ArgumentError(self, "%s takes 1 to 2 values, %d given" % (option_string, len(values)))
        super().__call__(parser, namespace, values, option_string)

def interface():
    """
    Interface for the build script.
    """
    parser = ArgumentParser(prog='Builder',
        description=usage,
        epilog='Used for development of custom scripting languages.')
    
    parser.add_argument('--cloc', action='store_true', help='Count lines of code in the various projects.')
    parser.add_argument('--todo', action='store_true', help='Check the todos in the various projects.')
    parser.add_argument('--clean', action='store_true', help='Clean the project.')
    parser.add_argument('-b', '--build', action='store_true', help='Run the full build system: premake, running make (if generated using premake).')
    parser.add_argument('--run', nargs='+', metavar=('project', 'args'), action=LimitedAppend, help='Specify which project to run. Default is \'none\'. Possible values are: ' + str(tools_projects) + '.')
    parser.add_argument('--convert', nargs=2, metavar=('input', 'output'), help='Convert a Cardinal library to a C string literal.')
    parser.add_argument('--amalgamation', nargs='?', default=False, const=True, metavar=('output'), help='Generate an amalgamation/single-header version of the Cardinal source code.')
    parser.add_argument('--test', action='store_true', help='Run the tests.')

    group = parser.add_argument_group('Build options', 'Build options to enable / disable features')
    group.add_argument('-p', '--premake', action='store_true', help='Run premake.')
    group.add_argument('--run-make', action='store_true', help='Run make.')
    group.add_argument('--dev', action='store_true', help='Run premake with the dev configuration.')

    group = parser.add_argument_group('Make options', 'Make options to enable / disable features')
    group.add_argument('-a', '--action', nargs='+', default=["gmake2"], help='Specify the premake action to run. Default is \'gmake2\'. Possible values are: ' + str(premake_actions) + '.')
    group.add_argument('-c', '--config', nargs='+', default=["dist"], help='Specify the configuration to build. Default is \'dist\'. Possible values are: ' + str(make_config) + '.')
    group.add_argument('-m', '--make', nargs='+', default=["all"], help='Specify the make configuration to build. Default is \'all\'. Possible values are: ' + str(make_build) + ', as well as the groups: ' + str(make_build_groups) + '.')

    group = parser.add_argument_group('Run options', 'Options to run the various created projects')
    group.add_argument('-rc', '--run-config', default="dist", help='Specify the configuration to build. Default is \'dist\'. Possible values are: ' + str(make_config) + '.')

    group = parser.add_argument_group('Benchmark options', 'Options to run the benchmark')
    group.add_argument('--benchmark', action='store_true', help='Run the benchmark.')
    group.add_argument('--html', action='store_true', help='Output the benchmark results to an HTML file.')
    group.add_argument('--baseline', action='store_true', help='Generate a baseline file.')
    group.add_argument('--graph', action='store_true', help='Display the benchmark results as a graph.')
    group.add_argument('--language', action="append", help='Which language(s) to run benchmarks for')
    group.add_argument('--type', nargs='?', default="all", help='Which specific benchmark(s) to run. Default is \'all\'.')

    main(parser.parse_args())

################################################################
# General definitions of project structure
################################################################

CRD_DIR = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))

STD_CRD = os.path.join("..", "src", "cardinal", "core", "core_source.crd")
STD_CPP = os.path.join("..", "src", "cardinal", "core", "core_source.inc")

# Locations of various files regarding premake
if os.name == 'nt':
    premake_exe = os.path.join(CRD_DIR, "utils", "build", "premake5.exe")
else:
    premake_exe = os.path.join(CRD_DIR, "utils", "build", "premake5")
premake_config = os.path.join(CRD_DIR, "utils", "build", "premake5.lua")
premake_dev_config = os.path.join(CRD_DIR, "utils", "build", "premake5_dev.lua")
make_dir =  os.path.join(CRD_DIR, "utils", "build")

# make groups
# Only used for the help message
make_config = ['debug', 'release', 'dist']
make_build_groups = ["core", "tools"]
make_build = ["cardinal", "wren", "cardinal_test", "wren_test", "sigil", "sigil_test", "clean", "all"]
run_config = {'debug': '-d', 'release': '-r', 'dist': ''}

# project groups
# These need to be kept in sync with the premake5.lua file
core_projects = ["cardinal", "wren"]
tools_projects = ["cardinal_test", "wren_test", "sigil_test"]

premake_actions = ["vs2019", "vs2017", "vs2015", "vs2013", "vs2012", "vs2010", "xcode4", "codelite", "codeblocks", "gmake", "gmake2", "gmake2-cpp14", "gmake2-cpp17", "gmake2-cpp20", "gmake2-cpplatest"]

################################################################
# Main entrypoint to the script
################################################################

if __name__ == '__main__':
    interface()
