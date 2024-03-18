#!/usr/bin/env python

import glob
import os
import re
import sys

from os.path import dirname, realpath

MAIN_DIR = dirname(dirname(dirname(realpath(__file__))))

TODO_PATTERN = re.compile(r'\s*// TODO:')
DOC_PATTERN = re.compile(r'\s*//')
DOC_PATTERN_START = re.compile(r'\s*/\*')
DOC_PATTERN_END = re.compile(r'.*\*/')
EXPECT_PATTERN = re.compile(r'// expect')

C_FORMAT_LINE = "{0:<15}  {1:>7}  {2:>7}  {3:>7}  {4:>7}  {5:>7}  {6:>7}  {7:>7}"
CUSTOM_FORMAT_LINE = "{0:<15}  {1:>7}  {2:>7}  {3:>7}  {4:>7}  {5:>7}  {6:>7}"

def c_metrics(label, directories):
  """Reports the metrics of one or more directories of C code."""
  num_files = 0
  num_semicolons = 0
  num_todos = 0
  num_code = 0
  num_docs = 0
  num_empty = 0
  for directory in directories:
    files = []
    extension = ('c', 'cpp', 'h')
    for ext in extension:
        files.extend(glob.iglob(directory + "/**/*." + ext, recursive=True))
    for source_path in files:
      num_files += 1
      with open(source_path, "r", encoding="utf-8") as input:
        comment = False
        for line in input:
          num_semicolons += line.count(';')
          match = TODO_PATTERN.match(line)
          if match:
            num_todos += 1
            continue
          match = DOC_PATTERN.match(line)
          if match:
            num_docs += 1
            continue
          if DOC_PATTERN_START.match(line):
            comment = True
            num_docs += 1
            continue
          if DOC_PATTERN_END.match(line):
            comment = False
            num_docs += 1
            continue
          stripped = line.strip()
          # Don't count { or } lines since custom's coding style puts them on
          # their own lines but they don't add anything meaningful to the
          # length of the program.
          if stripped == "" or stripped == "{" or stripped == "}":
            num_empty += 1
            continue
          if comment:
            num_docs += 1
            continue
          num_code += 1
  print(C_FORMAT_LINE.format(
      label, num_files, num_semicolons, num_todos, num_code, num_docs,
      num_empty, num_todos + num_docs + num_empty + num_code))

def custom_metrics(label, directories):
  """Reports the metrics of one or more directories of custom code."""
  num_files = 0
  num_empty = 0
  num_code = 0
  num_todos = 0
  num_expects = 0

  for directory in directories:
    for dir_path, dir_names, file_names in os.walk(directory):
      for file_name in file_names:
        if not file_name.endswith((".crd", ".wren")): continue
        file_path = os.path.join(dir_path, file_name)
        file_path = file_path.replace('\\', '/')
        num_files += 1
        with open(file_path, "r", encoding="utf-8", newline='', errors='replace') as input:
          data = input.read()
          lines = re.split('\n|\r\n', data)
          for line in lines:
            if line.strip() == "":
              num_empty += 1
              continue
            match = TODO_PATTERN.match(line)
            if match:
              num_todos += 1
              continue
            match = EXPECT_PATTERN.search(line)
            if match:
              num_expects += 1
              continue
            num_code += 1

  print(CUSTOM_FORMAT_LINE.format(
      label, num_files, num_todos, num_code, num_expects, num_empty,
      num_todos + num_code + num_expects + num_empty))
  
def iterateDirs(directory, indent):
  for dir in os.listdir(directory):
    if os.path.isdir(os.path.join(directory, dir)):
      c_metrics(indent + dir, [os.path.join(directory, dir)])
      iterateDirs(os.path.join(directory, dir), indent + "  ")

def printMetrics():
  print("------------------------------------------------------------------------------")
  print(C_FORMAT_LINE.format("", "files", "';'", "todos", "code", "comment", "empty", "total"))
  print("------------------------------------------------------------------------------")
  dirs = os.listdir(os.path.join(MAIN_DIR, "src"))
  for dir in dirs:
    src_dir = os.path.join(MAIN_DIR, "src", dir)
    c_metrics(dir, [src_dir])
    iterateDirs(src_dir, "  ")
    print("------------------------------------------------------------------------------")
  print()
  print(CUSTOM_FORMAT_LINE.format("", "files", "todos", "code", "expects", "empty", "total"))
  print("------------------------------------------------------------------------------")
  custom_metrics("crd_core", [os.path.join(MAIN_DIR, "src", "cardinal")])
  custom_metrics("test",      [os.path.join(MAIN_DIR, "utils", "test")])
  custom_metrics("benchmark",      [os.path.join(MAIN_DIR, "utils", "benchmark")])
  print("------------------------------------------------------------------------------")

if __name__ == '__main__':
  printMetrics()