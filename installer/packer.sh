#!/bin/bash

rm -f *.run
rm -f *.gz

binarycreator --hybrid -c config/config.xml -p packages anylink-linux-amd64.run
