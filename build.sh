set -e
x86_64-w64-mingw32-windres app.rc -O coff -o app.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wno-implicit-fallthrough -Wno-misleading-indentation -municode -mwindows -static $DEF main.cpp app.o -o ${OUT:-D1MM3R.exe} -lgdiplus -ldwmapi -ldxva2 -lshell32 -lole32 -ladvapi32 -lgdi32 -luser32
x86_64-w64-mingw32-strip ${OUT:-D1MM3R.exe}
