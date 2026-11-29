@echo off
setlocal
cd /d "%~dp0"

rem Diagnostico do audio: CV_AUDIO_LOG=1 escreve no run-log.txt (ao lado do exe) linhas "[audio] ..."
rem   - "voice index": quantos arquivos de sound/voice foram indexados por conteudo
rem   - "SetData ... class=voice|music reason=content|registry|default": como cada faixa foi classificada
rem   - "read ...": leituras de arquivos em sound/ (segunda chance, por endereco)
rem Jogue ate ouvir falas e musica, mexa nos volumes Musica / Vozes, feche o jogo e envie o run-log.txt.

set "CV_AUDIO_LOG=1"
start "" /D "%~dp0build-release\bin" "%~dp0build-release\bin\CodeVeronicaPort_US.exe"

echo.
echo Jogo aberto com o diagnostico de audio.
echo   Log: %~dp0build-release\bin\run-log.txt  (procure por "[audio]")
echo.
echo Esta janela fecha sozinha em 5 segundos...
timeout /t 5 >nul
