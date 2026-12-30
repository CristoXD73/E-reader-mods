@echo off
rem Starts the app if it is not running yet (a second one simply ends by itself), waits until it answers, then opens it.
start "" "%~dp0venv\Scripts\pythonw.exe" "%~dp0drop.py"
curl.exe -s -o nul --retry 20 --retry-delay 1 --retry-connrefused http://127.0.0.1:8767/shelf
start "" http://127.0.0.1:8767
