# Stopping a background shell task on Windows leaves its child script tree running

TaskStop (and killing the top bash PID) does not kill the MSYS/Git-bash child that runs the
script body, nor its capture/example processes; two "stopped" benchmark runs kept executing
and their scenes overlapped with the replacement run, contaminating measurements (the user
saw multiple test windows at once). Kill by TREE before restarting any runner:
taskkill /F /PID <top> /T, or find survivors via
Get-CimInstance Win32_Process | Where CommandLine -match <script>, and verify zero
capture processes remain before relaunching. Benchmarks must always own the machine alone.
