@echo off
cd /d "%~dp0.."
if not exist data mkdir data
if not exist data\job_a.txt fsutil file createnew data\job_a.txt 102400
if not exist data\job_b.txt fsutil file createnew data\job_b.txt 307200
if not exist data\job_c.txt fsutil file createnew data\job_c.txt 51200
if not exist data\job_d.txt fsutil file createnew data\job_d.txt 204800
if not exist data\job_e.txt fsutil file createnew data\job_e.txt 153600
echo [OK] jobs a=100K b=300K c=50K d=200K e=150K KiB
exit /b 0