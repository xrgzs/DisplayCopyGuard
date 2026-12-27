#pragma once

#include <windows.h>
#include <string>

// 应用设置，持久化在 HKCU\Software\DisplayCopyGuard。
struct AppSettings
{
	int  width = 1920;          // 目标分辨率宽度
	int  height = 1080;         // 目标分辨率高度
	int  refreshHz = 60;        // 目标刷新率，0 表示不限制
	bool autoStart = true;      // 开机自启动
	bool guardEnabled = true;   // 是否强制复制模式并应用分辨率
	int  enforceIntervalSec = 5; // 周期性校验间隔（秒）
};

AppSettings LoadSettings();
void        SaveSettings(const AppSettings& settings);

// 首次运行时设置键尚不存在。
bool SettingsKeyExists();

bool IsAutoStartEnabled();
void SetAutoStart(bool enable);

std::wstring GetExecutablePath();
