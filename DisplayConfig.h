#pragma once

#include <windows.h>
#include <string>

// 目标显示模式。
struct DisplayTarget
{
	int width = 1920;
	int height = 1080;
	int refreshHz = 60; // 0 表示不限制刷新率
};

// 当前显示配置快照。
struct DisplayStatus
{
	int  activeDisplayCount = 0; // 处于活动状态的显示路径数量
	int  uniqueSourceCount = 0;  // 不同显示源数量，1 且多路径即复制模式
	bool isClone = false;
	int  width = 0;
	int  height = 0;
	int  refreshHz = 0;
	bool matchesTarget = false;
	LONG lastError = ERROR_SUCCESS;
	std::wstring detail;
};

DisplayStatus QueryDisplayStatus();

// 强制复制模式并把分辨率/刷新率调整到目标值。
// 返回值表示最终是否已经符合目标。
bool EnsureCloneMode(const DisplayTarget& target, DisplayStatus* outStatus);

bool MatchesTarget(const DisplayStatus& status, const DisplayTarget& target);

std::wstring DescribeDisplayStatus(const DisplayStatus& status, const DisplayTarget& target);
