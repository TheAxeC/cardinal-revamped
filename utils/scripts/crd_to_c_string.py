#!/usr/bin/env python
# coding: utf-8

import argparse
import glob
import os.path
import re

# The source for the modules that are built into the VM or CLI are turned
# include C string literals. This way they can be compiled directly into the
# code so that file IO is not needed to find and read them.
#
# These string literals are stored in files with a ".inc" extension and
# #included directly by other source files.

PREAMBLE = """// Generated automatically. Do not edit.
static const char* {0}ModuleSource =
{1};
"""

def crd_to_c_string(input_path, source_lines, module):
    source = ""
    for line in source_lines:
        line = line.replace("\\", "\\\\")
        line = line.replace('"', "\\\"")
        line = line.replace("\n", "\\n\"")
        if source: source += "\n"
        source += '"' + line

    return PREAMBLE.format(module, source)

def convert(output, input):
    with open(input, "r") as f:
        source_lines = f.readlines()
    module = os.path.splitext(os.path.basename(input))[0]
    module = module.replace("_source", "")
    c_source = crd_to_c_string(input, source_lines, module)
    with open(output, "w") as f:
        f.write(c_source)

def main():
    parser = argparse.ArgumentParser(description="Convert a Cardinal library to a C string literal.")
    parser.add_argument("output", help="The output file to write")
    parser.add_argument("input", help="The source .crd file")
    args = parser.parse_args()
    convert(args.output, args.input)

if __name__ == '__main__':
    main()
