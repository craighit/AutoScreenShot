# AutoScreenShot Build Script (PowerShell)
# Using Cygwin G++ Compiler

Write-Host "Building AutoScreenShot..." -ForegroundColor Green

# Check if Cygwin G++ is installed
try {
    $gppVersion = g++ --version 2>$null
    if ($LASTEXITCODE -eq 0) {
        Write-Host "Found G++ Compiler:" -ForegroundColor Green
        Write-Host $gppVersion[0] -ForegroundColor Yellow
    } else {
        throw "G++ not found"
    }
} catch {
    Write-Host "Error: Cygwin G++ compiler not found" -ForegroundColor Red
    Write-Host "Please ensure Cygwin is properly installed and g++ is in PATH" -ForegroundColor Yellow
    Write-Host "Cygwin download: https://www.cygwin.com/" -ForegroundColor Cyan
    Read-Host "Press any key to exit"
    exit 1
}

# Check if source file exists
if (-not (Test-Path "AutoScreenShot.cpp")) {
    Write-Host "Error: AutoScreenShot.cpp source file not found" -ForegroundColor Red
    Read-Host "Press any key to exit"
    exit 1
}

# Compile the program
Write-Host "Compiling..." -ForegroundColor Yellow
$compileResult = g++ -std=c++17 -O2 -mwindows AutoScreenShot.cpp -o AutoScreenShot.exe -lshell32 -luser32 -lgdi32 -lole32 -luuid 2>&1

if ($LASTEXITCODE -eq 0) {
    Write-Host ""
    Write-Host "Build successful!" -ForegroundColor Green
    Write-Host "Executable: AutoScreenShot.exe" -ForegroundColor Cyan
    
    # Show file information
    if (Test-Path "AutoScreenShot.exe") {
        $fileSize = (Get-Item "AutoScreenShot.exe").Length
        $fileSizeKB = [math]::Round($fileSize / 1KB, 1)
        Write-Host "File size: $fileSizeKB KB" -ForegroundColor Yellow
    }
    
    Write-Host ""
    Write-Host "Usage:" -ForegroundColor Green
    Write-Host "1. Double-click AutoScreenShot.exe to run" -ForegroundColor White
    Write-Host "2. Right-click system tray icon for settings" -ForegroundColor White
    Write-Host "3. Screenshots saved to: Documents\AutoScreenShot\" -ForegroundColor White
    Write-Host ""
} else {
    Write-Host ""
    Write-Host "Build failed!" -ForegroundColor Red
    Write-Host "Error details:" -ForegroundColor Red
    Write-Host $compileResult -ForegroundColor Red
    Write-Host ""
    Write-Host "Please check:" -ForegroundColor Yellow
    Write-Host "1. Source file syntax errors" -ForegroundColor White
    Write-Host "2. Cygwin installation" -ForegroundColor White
    Write-Host "3. Correct directory" -ForegroundColor White
}

