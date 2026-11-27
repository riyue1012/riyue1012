' 静默启动网易云非官方 API（无窗口），node 完整路径 + start.js
Set WshShell = CreateObject("WScript.Shell")
WshShell.CurrentDirectory = "C:\Users\Lenovo\Desktop\Cyrene桌宠移植小智\05-音乐方案\netease-api"
WshShell.Run """C:\Program Files\nodejs\node.exe"" start.js", 0, False