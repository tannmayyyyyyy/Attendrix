ATTENDRIX - Student Login + Attendance Tracker

HOW TO RUN (Windows)
  1. Extract the zip to a folder.
  2. Double-click run.bat (needs gcc / MinGW in PATH).
  3. The browser opens http://localhost:8080
     If it opens before the server is ready, press refresh.
  4. Keep the black window open while using the site.

Linux / Mac: run  sh run.sh  and open http://localhost:8080

Dev-C++ / Code::Blocks instead of run.bat:
  - Compile tracker.c to tracker.exe.
  - Compile server.c to server.exe, adding -lws2_32 to the linker options.
  - Keep both .exe files next to the web folder, then run server.exe.

FILES
  server.c    web server + register/login (C)
  tracker.c   your attendance tracker (C)
  web/        HTML pages and style.css
  students.txt, attendance_*.txt are created automatically.

HOW IT WORKS
  Browser form -> server.c checks the login -> server.c runs tracker.c,
  "types" the menu choices into it -> the result is shown as a web page.
