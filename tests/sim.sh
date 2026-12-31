#!/bin/sh
# Linux and macOS: needs only mono-mcs. Windows: use tests/NetSim.ps1.
set -e
cd "$(dirname "$0")/.."
mkdir -p work
mcs -langversion:5 -nologo -out:work/NetSim.exe src/Pose.cs src/LinkWire.cs src/PartyLink.cs src/Pilot.cs tests/NetSim.cs
mono work/NetSim.exe "$@"
