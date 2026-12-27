#include "framework.h"
#include "DisplayConfig.h"

#include <cstdlib>
#include <cstdio>
#include <set>
#include <vector>

namespace
{
struct SourceKey
{
	LUID adapter;
	UINT32 id;

	bool operator<(const SourceKey& other) const
	{
		if (adapter.HighPart != other.adapter.HighPart) return adapter.HighPart < other.adapter.HighPart;
		if (adapter.LowPart != other.adapter.LowPart) return adapter.LowPart < other.adapter.LowPart;
		return id < other.id;
	}
};

bool QueryActivePaths(std::vector<DISPLAYCONFIG_PATH_INFO>& paths, std::vector<DISPLAYCONFIG_MODE_INFO>& modes)
{
	for (int attempt = 0; attempt < 4; ++attempt)
	{
		UINT32 pathCount = 0;
		UINT32 modeCount = 0;
		if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
		{
			return false;
		}

		paths.resize(pathCount);
		modes.resize(modeCount);

		const LONG rc = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount,
										   modes.data(), nullptr);
		if (rc == ERROR_SUCCESS)
		{
			paths.resize(pathCount);
			modes.resize(modeCount);
			return true;
		}
		if (rc != ERROR_INSUFFICIENT_BUFFER)
		{
			return false;
		}
	}
	return false;
}

// 在显示器支持的 32 位模式中寻找最接近目标的分辨率/刷新率组合。
bool FindBestMode(const wchar_t* device, const DisplayTarget& target, DEVMODEW* outMode)
{
	DEVMODEW dm{};
	DEVMODEW best{};
	bool found = false;
	int bestScore = INT_MAX;

	for (DWORD index = 0;; ++index)
	{
		dm = {};
		dm.dmSize = sizeof(dm);
		if (!EnumDisplaySettingsExW(device, index, &dm, 0))
		{
			break;
		}

		if (dm.dmBitsPerPel != 32) continue;
		if (static_cast<int>(dm.dmPelsWidth) != target.width) continue;
		if (static_cast<int>(dm.dmPelsHeight) != target.height) continue;

		const int score = target.refreshHz > 0
							  ? abs(static_cast<int>(dm.dmDisplayFrequency) - target.refreshHz)
							  : -static_cast<int>(dm.dmDisplayFrequency);

		if (score < bestScore)
		{
			bestScore = score;
			best = dm;
			found = true;
		}
	}

	if (found)
	{
		*outMode = best;
	}
	return found;
}

bool ApplyModeToDevice(const wchar_t* device, const DisplayTarget& target)
{
	DEVMODEW mode{};
	if (!FindBestMode(device, target, &mode))
	{
		return false;
	}

	mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
	if (target.refreshHz > 0)
	{
		mode.dmFields |= DM_DISPLAYFREQUENCY;
	}

	LONG rc = ChangeDisplaySettingsExW(device, &mode, nullptr, CDS_UPDATEREGISTRY, nullptr);
	if (rc == DISP_CHANGE_SUCCESSFUL)
	{
		return true;
	}

	// 某些驱动拒绝显式刷新率，退化为只改分辨率。
	mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
	rc = ChangeDisplaySettingsExW(device, &mode, nullptr, CDS_UPDATEREGISTRY, nullptr);
	return rc == DISP_CHANGE_SUCCESSFUL;
}

bool ApplyModeToActiveDisplays(const DisplayTarget& target)
{
	bool applied = false;

	// 复制模式下所有显示器共享同一个源模式，优先处理主显示器。
	for (int pass = 0; pass < 2; ++pass)
	{
		for (DWORD index = 0;; ++index)
		{
			DISPLAY_DEVICEW dd{};
			dd.cb = sizeof(dd);
			if (!EnumDisplayDevicesW(nullptr, index, &dd, 0))
			{
				break;
			}

			if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
			if (dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) continue;

			const bool isPrimary = (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
			if (pass == 0 && !isPrimary) continue;
			if (pass == 1 && isPrimary) continue;

			if (ApplyModeToDevice(dd.DeviceName, target))
			{
				applied = true;
			}
		}
	}

	return applied;
}
}

DisplayStatus QueryDisplayStatus()
{
	DisplayStatus status;

	std::vector<DISPLAYCONFIG_PATH_INFO> paths;
	std::vector<DISPLAYCONFIG_MODE_INFO> modes;
	if (!QueryActivePaths(paths, modes))
	{
		status.detail = L"无法读取显示配置";
		return status;
	}

	status.activeDisplayCount = static_cast<int>(paths.size());

	std::set<SourceKey> sources;
	for (const auto& path : paths)
	{
		sources.insert(SourceKey{path.sourceInfo.adapterId, path.sourceInfo.id});
	}
	status.uniqueSourceCount = static_cast<int>(sources.size());
	status.isClone = status.activeDisplayCount > 1 && status.uniqueSourceCount == 1;

	DEVMODEW dm{};
	dm.dmSize = sizeof(dm);
	if (EnumDisplaySettingsExW(nullptr, ENUM_CURRENT_SETTINGS, &dm, 0))
	{
		status.width = static_cast<int>(dm.dmPelsWidth);
		status.height = static_cast<int>(dm.dmPelsHeight);
		status.refreshHz = static_cast<int>(dm.dmDisplayFrequency);
	}

	return status;
}

bool MatchesTarget(const DisplayStatus& status, const DisplayTarget& target)
{
	if (status.activeDisplayCount > 1 && !status.isClone)
	{
		return false;
	}
	if (status.width != target.width || status.height != target.height)
	{
		return false;
	}
	if (target.refreshHz > 0 && abs(status.refreshHz - target.refreshHz) > 1)
	{
		return false;
	}
	return true;
}

bool EnsureCloneMode(const DisplayTarget& target, DisplayStatus* outStatus)
{
	DisplayStatus status = QueryDisplayStatus();

	if (status.activeDisplayCount > 1 && !status.isClone)
	{
		LONG rc = SetDisplayConfig(0, nullptr, 0, nullptr, SDC_TOPOLOGY_CLONE | SDC_APPLY | SDC_SAVE_TO_DATABASE);
		if (rc != ERROR_SUCCESS)
		{
			rc = SetDisplayConfig(0, nullptr, 0, nullptr, SDC_TOPOLOGY_CLONE | SDC_APPLY);
		}
		status = QueryDisplayStatus();
		status.lastError = rc;
	}

	if (status.width != target.width || status.height != target.height ||
		(target.refreshHz > 0 && abs(status.refreshHz - target.refreshHz) > 1))
	{
		ApplyModeToActiveDisplays(target);
		status = QueryDisplayStatus();
	}

	status.matchesTarget = MatchesTarget(status, target);
	if (outStatus)
	{
		*outStatus = status;
	}
	return status.matchesTarget;
}

std::wstring DescribeDisplayStatus(const DisplayStatus& status, const DisplayTarget& target)
{
	const wchar_t* mode = status.activeDisplayCount <= 1
							  ? L"单屏"
							  : (status.isClone ? L"复制模式" : L"扩展模式");

	wchar_t buffer[512];
	swprintf_s(buffer, _countof(buffer),
			   L"当前：%d 个显示器，%s，%dx%d @ %dHz\n"
			   L"目标：%dx%d @ %dHz%s",
			   status.activeDisplayCount, mode, status.width, status.height, status.refreshHz,
			   target.width, target.height, target.refreshHz,
			   MatchesTarget(status, target) ? L"（已符合）" : L"（未符合）");

	return buffer;
}
