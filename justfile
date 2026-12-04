set windows-shell := ["powershell.exe", "-NoLogo", "-NoProfile", "-Command"]
set quiet := true

build:
    cmake --build --preset release