#!/bin/bash

rm -f *.run
rm -f *.gz

binarycreator --hybrid -c config/config.xml -p packages MistBridge-linux-amd64.run
