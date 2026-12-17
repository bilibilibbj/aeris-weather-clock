@echo off
echo Building AERIS-Monitor.exe (GUI + CLI + MP4 support)...
python -m pip install pyinstaller psutil bleak pillow imageio imageio-ffmpeg
python -m PyInstaller --onefile --console --name AERIS-Monitor --noconfirm aeris_gui.py
echo.
echo Output: dist\AERIS-Monitor.exe
pause
