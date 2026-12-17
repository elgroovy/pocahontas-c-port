#!/bin/bash
# usage: tools/ida/dis.sh <start-hex> <end-hex> [<start> <end> ...]   linear disassembly of ranges from a scratch copy of the database
cd "$(dirname "$0")/../.."
cp ida/pocahontas.i64 ida/scratch.i64; : > ida/range_in.txt
while [ -n "$1" ]; do echo "$1 $2" >> ida/range_in.txt; shift 2; done
"/c/Program Files/IDA Professional 9.3/idat.exe" -A -S"tools\\ida\\dis_range.py" ida/scratch.i64 >/dev/null 2>&1
cat ida/range_out.txt; rm -f ida/scratch.*
