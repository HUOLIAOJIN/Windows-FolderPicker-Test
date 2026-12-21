# Windows 原生文件夹选择器独立测试

## 用途
这是一个独立的 Win32/C++ 小程序，只用于测试 Windows 原生文件夹选择窗口。
不依赖 Flutter，不会修改 hlbmerge 项目，也不会改动录播姬配置。

## 编译
1. 解压本目录。
2. 打开 Visual Studio 的 **x64 Native Tools PowerShell**。
3. `cd` 到本目录。
4. 执行：

   ```powershell
   .\build.ps1
   ```

## 运行
执行：

```powershell
.\build\FolderPickerNativeTest.exe
```

按 Enter 打开文件夹选择窗口；输入 `q` 后回车退出。
每次选中的文件夹会作为下一次打开的初始目录，方便重复测试切换目录。

## 日志说明
程序输出 COM 创建、选项设置、初始目录解析和 SetFolder 的耗时。
`Show()` 的耗时包含整个对话框打开期间的用户操作时间，**不能直接等同于文件列表加载耗时**。

## 与录播姬实现的对应
- `IFileOpenDialog`
- `FOS_PICKFOLDERS`
- `FOS_FORCEFILESYSTEM`
- `FOS_NOVALIDATE`
- `SetTitle`
- `SHCreateItemFromParsingName` + `SetFolder`
- `Show`

本测试使用 `Show(nullptr)`，即不指定 owner HWND。录播姬会传入 WPF 主窗口 HWND；
如果本测试证明 Shell 对话框本身流畅，下一步再增加一个原生窗口作为 owner，进行更严格的对照。
