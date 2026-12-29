zig cc -target x86_64-windows-gnu -O2 -s main.c data.S -lole32 -luuid -lgdi32 -luser32 -lwinmm -Wl,--subsystem,windows -municode -o ../StormScapeStereo-IntegerSmooth.exe
