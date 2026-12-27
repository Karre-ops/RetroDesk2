#!/bin/bash
# Grafische Installation neben einem vorhandenen DOS: test/install.sh mit FALL=2, auf einer eigenen Platte (obj/inst2_hd.img)
cd "$(dirname "$0")/.." && FALL=2 exec bash test/install.sh
