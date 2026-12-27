#include "framework.h"
#include "Settings.h"

namespace
{
const wchar_t* kAppKey = L"Software\\DisplayCopyGuard";
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* kRunValue = L"DisplayCopyGuard";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD defaultValue)
{
	DWORD value = 0;
	DWORD size = sizeof(value);
	DWORD type = 0;
	if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size) == ERROR_SUCCESS &&
		type == REG_DWORD && size == sizeof(value))
	{
		return value;
	}
	return defaultValue;
}

void WriteDword(HKEY key, const wchar_t* name, DWORD value)
{
	RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}
}

AppSettings LoadSettings()
{
	AppSettings settings;

	HKEY key = nullptr;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppKey, 0, KEY_READ, &key) == ERROR_SUCCESS)
	{
		settings.width = static_cast<int>(ReadDword(key, L"Width", static_cast<DWORD>(settings.width)));
		settings.height = static_cast<int>(ReadDword(key, L"Height", static_cast<DWORD>(settings.height)));
		settings.refreshHz = static_cast<int>(ReadDword(key, L"RefreshHz", static_cast<DWORD>(settings.refreshHz)));
		settings.autoStart = ReadDword(key, L"AutoStart", settings.autoStart ? 1 : 0) != 0;
		settings.guardEnabled = ReadDword(key, L"GuardEnabled", settings.guardEnabled ? 1 : 0) != 0;
		settings.enforceIntervalSec =
			static_cast<int>(ReadDword(key, L"EnforceIntervalSec", static_cast<DWORD>(settings.enforceIntervalSec)));
		RegCloseKey(key);
	}

	if (settings.enforceIntervalSec < 1) settings.enforceIntervalSec = 1;
	if (settings.enforceIntervalSec > 3600) settings.enforceIntervalSec = 3600;

	return settings;
}

void SaveSettings(const AppSettings& settings)
{
	HKEY key = nullptr;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
		ERROR_SUCCESS)
	{
		return;
	}

	WriteDword(key, L"Width", static_cast<DWORD>(settings.width));
	WriteDword(key, L"Height", static_cast<DWORD>(settings.height));
	WriteDword(key, L"RefreshHz", static_cast<DWORD>(settings.refreshHz));
	WriteDword(key, L"AutoStart", settings.autoStart ? 1 : 0);
	WriteDword(key, L"GuardEnabled", settings.guardEnabled ? 1 : 0);
	WriteDword(key, L"EnforceIntervalSec", static_cast<DWORD>(settings.enforceIntervalSec));

	RegCloseKey(key);
}

bool SettingsKeyExists()
{
	HKEY key = nullptr;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
	{
		return false;
	}
	RegCloseKey(key);
	return true;
}

bool IsAutoStartEnabled()
{
	HKEY key = nullptr;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
	{
		return false;
	}

	const LONG rc = RegQueryValueExW(key, kRunValue, nullptr, nullptr, nullptr, nullptr);
	RegCloseKey(key);
	return rc == ERROR_SUCCESS;
}

void SetAutoStart(bool enable)
{
	HKEY key = nullptr;
	if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
		ERROR_SUCCESS)
	{
		return;
	}

	if (enable)
	{
		const std::wstring command = L"\"" + GetExecutablePath() + L"\" --tray";
		RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
					   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
	}
	else
	{
		RegDeleteValueW(key, kRunValue);
	}

	RegCloseKey(key);
}

std::wstring GetExecutablePath()
{
	std::wstring path(MAX_PATH, L'\0');
	for (;;)
	{
		const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
		if (length == 0)
		{
			return std::wstring();
		}
		if (length < path.size())
		{
			path.resize(length);
			return path;
		}
		path.resize(path.size() * 2);
	}
}
