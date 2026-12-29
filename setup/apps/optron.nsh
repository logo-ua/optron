; OPTRON, the viewer and player. In the registry and on the disk it is written as it always was: Optron.
!define NAME "OPTRON"
!define EXE "Optron.exe"
!define FOLDER "$LOCALAPPDATA\Programs\Optron"
!define KEY "Optron"
!define ID "Optron.Viewer"
!define POLITE "0"
!define HEAVY
!define DESKTOP
!define OWN_LINK ; the program puts itself into the Start menu

; before version 2.0 it was called Oko
!macro BEFORE
  ; $R8: the preview with Space, on after the first installation; later the choice of the user stays
  StrCpy $R8 "1"
  ${If} $Before != ""
    ReadRegStr $R8 HKCU "${RUN}" "Optron"
  ${EndIf}
  ReadRegStr $R9 HKCU "${UNINSTALL}\Oko" "InstallLocation"
  ${If} $R9 != ""
    StrCpy $Former 1
    ReadRegStr $R8 HKCU "${RUN}" "Oko"
  ${Else}
    StrCpy $R9 "$LOCALAPPDATA\Programs\Oko"
  ${EndIf}
  ${If} ${FileExists} "$R9\Oko.exe"
    ExecWait '"$R9\Oko.exe" --quit'
  ${EndIf}
!macroend

!macro AFTER
  ; kinds of files, the Start menu; takes over the settings of Oko and removes its entries
  ExecWait '"$INSTDIR\${EXE}" --register'
  gc::step 92
  ${If} $R8 != ""
    gc::launch "$INSTDIR\${EXE}" "--agent-on" "" ""
    Pop $0
  ${EndIf}
  ${If} ${FileExists} "$R9\Oko.exe"
    gc::stop "$R9\Oko.exe" 0
    Pop $0
    Delete "$R9\Oko.exe"
    Delete "$R9\oko-media.dll"
    Delete "$R9\oko-vector.dll"
    Delete "$R9\pdfium.dll"
    Delete "$R9\gsdll64.dll"
    Delete "$R9\LICENSES.txt"
    Delete "$R9\uninstall.exe"
    RMDir "$R9"
  ${EndIf}
!macroend

!macro REMOVE
  ${If} $Switch = 1
    ExecWait '"$INSTDIR\${EXE}" --unregister forget'
  ${Else}
    ExecWait '"$INSTDIR\${EXE}" --unregister'
  ${EndIf}
  gc::stop "$INSTDIR\${EXE}" 1
  Pop $0
  !insertmacro FORGET_START "Optron"
  RMDir /r "$LOCALAPPDATA\Optron\shaders"
!macroend
!macro FORGET
  RMDir /r "$LOCALAPPDATA\Optron"
!macroend
