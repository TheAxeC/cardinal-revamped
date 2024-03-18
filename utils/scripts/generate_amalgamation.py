#!/usr/bin/env python3

import sys
from os.path import basename, dirname, join, realpath, isfile
from glob import iglob
import re

CRD_DIR = dirname(dirname(realpath(__file__)))

# Necessary to resolve includes
INCLUDE_PATTERN = re.compile(r'^\s*#include "([\w\/.]+)"')
GUARD_PATTERN = re.compile(r'^#pragma once')

# Necessary to inline variable
# to avoid multiple definition errors
# CLASS_PATTERN = re.compile(r'^class ([\w]+)')
# STRUCT_PATTERN = re.compile(r'^struct ([\w]+)')
# CLASS_USAGE_PATTERN = re.compile(r'[\w\*\s]+\s([\w]+)::.*[{,]\s*$')
# CLASS_USAGE_PATTERN2 = re.compile(r'([\w]+)::')
# RETURN_MATCH = re.compile(r'^\s*return')
# PRIM_FUNC_MATCH = re.compile(r'^primitiveFuncList')
# PRIM_MAP_MATCH = re.compile(r'^primitiveMap')

# Find a file in the different folders of the src dir.
def find_file(filename):
  names = [
    join(CRD_DIR, '..', 'src', 'include', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', 'vm', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', 'utils', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', 'objects', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', 'core', filename),
    join(CRD_DIR, '..', 'src', 'cardinal', 'compiler', filename)
  ]
  for f in names:
    if isfile(f):
      return f
  raise Exception('File "{0}" not found!'.format(filename))

# Prints a plain text file, adding comment markers.
def add_comment_file(out, filename):
  with open(filename, 'r') as f:
    for line in f:
      out.write('// ')
      out.write(line)

# Prints the given C source file, recursively resolving local #includes.
def add_file(seen_files, classes, out, filename):
  bname = basename(filename)
  # Only include each file at most once.
  if bname in seen_files:
    return
  once = False

  out.write('// BEGIN FILE "{0}"\n'.format(bname))
  with open(filename, 'r') as f:
    for line in f:
      m = INCLUDE_PATTERN.match(line)
      g = GUARD_PATTERN.match(line)
      # cls = CLASS_PATTERN.match(line)
      # cls2 = STRUCT_PATTERN.match(line)
      # cls_use = CLASS_USAGE_PATTERN.match(line)
      # cls_use2 = CLASS_USAGE_PATTERN2.match(line)
      if m:
        add_file(seen_files, classes, out, find_file(m.group(1)))
      elif g:
        once = True
      # elif cls_use and not RETURN_MATCH.match(line) and cls_use.group(1) in classes:
      #   out.write("inline " + line)
      # elif cls_use2 and cls_use2.group(1) in classes:
      #   out.write("inline " + line)
      # elif PRIM_FUNC_MATCH.match(line) or PRIM_MAP_MATCH.match(line):
      #   out.write("inline " + line)
      else:
        out.write(line)
      # if cls:
      #   classes.add(cls.group(1))
      # if cls2:
      #   classes.add(cls2.group(1))
        
  out.write('// END FILE "{0}"\n'.format(bname))

  # Only skip header files which use #ifndef guards.
  # This is necessary because of the X Macro technique.
  if once:
    seen_files.add(bname)

####################
# WRITING THE FILE #
####################
def generate(output=None):
  seen_files = set()
  classes = set()
  if output is None or output is True: output = join(CRD_DIR, '..', 'src', 'include', 'cardinal.hpp')
  out = open(output, "w")
  # Print license on top.
  add_comment_file(out, join(CRD_DIR, '../LICENSE'))
  out.write('\n\n')
  out.write('// requires C++17 due to inlining variables\n')
  out.write('// This is necessary in order to avoid multiple definitions errors\n')
  out.write('#pragma once\n')
  out.write('#define CRD_CODE inline \n')
  # Source files.
  add_file(seen_files, classes, out, join(CRD_DIR, '..', 'src', 'include', 'cardinal.h'))
  # Must be included here because of conditional compilation.
  add_file(seen_files, classes, out, join(CRD_DIR, '..', 'src', 'cardinal', 'utils', 'debug.h'))
  for f in iglob(join(CRD_DIR, '..', 'src', 'cardinal', '**', '*.cpp')):
    add_file(seen_files, classes, out, f)
  out.close()
  print('Amalgamation generated at "{0}"'.format(output))

if __name__ == '__main__':
  generate()