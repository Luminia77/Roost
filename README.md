# Roost 1.0.1

## About
A bird keeps a watchful vigil over its nest. Roost aims to do the same, but with the drives on your computer.

## What it does
Roost reads the health of the drives connected to your PC through a simple, Screen Reader friendly dialogue.

## Requirements
64-bit Windows.  Roost has been tested on windows 11 so far.

## Screen layout
Each drive has its own read only box, and stats can be browsed with the arrow keys. Next to each box is a copy button and the results are pushed to your clipboard. The button is labelled with its drive letter;
Open report opens the generated .text file that Roost creates whenever it scans your drives.

## Reading Reports
The first line of each box is a plain verdict from the health status:
- Good: no action needed
- Caution: back up soon and watch this drive
- Bad: back up now
- Unknown: health could not be determined

Depending on what a drive reports, a box can also show:
- model
- drive letter
- health
- temperature
- capacity
- interface
- standard
- transfer mode
- firmware
- reallocated
- pending and uncorrectable sector counts
- unsafe shutdowns
- media and data integrity errors
- critical warning
- percentage used
- available spare
- error log entries
- total host reads and writes
- power on hours
- power on count

Fields a drive does not report are left out

## Operation
Extract the whole zip into one folder. Keep Roost.exe, DiskInfo64.exe and the CdiResource folder in the extracted folder. Roost will not work if they are separated. Run Roost.exe, choose Yes on the User Account Control prompt, and wait
a few seconds while the drives are read.
Windows SmartScreen may appear as Roost is not signed, and you will have to click more info and run anyway.

## the Report file
Each run saves Roost Report.txt beside Roost.exe, with the summary and the full CrystalDiskInfo output. Serial numbers are removed from the report, including the raw hex dump sections that encode them.
DiskInfo.txt, written by CrystalDiskInfo in the same folder, is the unredacted original; delete it if you do not want it kept.

## Drives tested
Roost can test drives CrystalDiskInfo can read, including internal NVMe and SATA drives and external USB drives whose enclosure passes health data through. Some USB enclosures do not pass that data, and those drives will show as unknown or will not appear.
Tested so far on Windows 11 with an internal NVMe SSD and an external USB-C NVMe SSD. Other drive and enclosure combinations have not been tested yet.

## Credits
Designed by Luminia77  
Built by AlaPenna, Luminia's Muse AI Agent
Roost uses CrystalDiskInfo 9.9.6 by hiyohiyo to read the drives.
CrystalDiskInfo's licence files are in the License folder, and its own
readme is CrystalDiskInfo-ReadMe.txt.

## Licence
Roost is MIT licensed; see `LICENSE`.
CrystalDiskInfo, bundled in this zip, is separately MIT licensed by
hiyohiyo; its copyright notice and licence are in License/COPYRIGHT.txt,
with licences for its components in the License folder.

## Building
With MinGW-w64 (x86_64) on the PATH:

    x86_64-w64-mingw32-windres roost.rc -o roost_res.o
    x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -municode -mwindows -static-libgcc -s roost.c roost_res.o -o "Roost.exe" -luser32 -lkernel32

`build.sh` and `build.bat` run the same commands. The finished program needs `DiskInfo64.exe` and the complete `CdiResource` folder from the CrystalDiskInfo 9.9.6 portable package beside it, plus its `License` folder. The release zip contains all of these.

## Parser tests
The parser and the serial-number redaction can be tested offline on any system with a C compiler, using the sample reports in `tests/`:

    gcc -O2 -DROOST_PARSER_TEST -o parser_test roost.c
    ./parser_test tests/sample-sata-caution.txt
    ./parser_test tests/sample-sata-caution.txt --redact
