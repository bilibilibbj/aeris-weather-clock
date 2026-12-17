@echo off
echo Installing AERIS-Monitor dependencies...
python -m pip install --upgrade pip
python -m pip install psutil bleak pillow imageio imageio-ffmpeg
echo.
echo Done. Run: python aeris_gui.py
pause
