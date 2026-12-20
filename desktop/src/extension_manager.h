#pragma once

#include <windows.h>
#include <string>
#include <vector>

struct ExtensionEntry {
    std::wstring id;
    std::wstring name;
    std::wstring version;
    std::wstring description;
    std::wstring folderPath;
    std::wstring iconPath;
    std::wstring popupPage;
    std::wstring optionsPage;
    bool enabled = true;
    bool isUnpacked = false;
};

struct ExtensionStoredRecord {
    std::wstring id;
    bool isUnpacked = false;
    std::wstring folderPath;
};

std::wstring GetManagedExtensionsDir();
std::vector<ExtensionStoredRecord> LoadExtensionRecords();
void SaveExtensionRecord(const std::wstring& id, bool isUnpacked, const std::wstring& folderPath);
void RemoveExtensionRecord(const std::wstring& id);

std::wstring ExtractChromeStoreId(const std::wstring& input);

bool DownloadAndUnpackChromeStoreExtension(
    const std::wstring& storeId,
    std::wstring& outFolder,
    std::wstring& outError
);

void EnrichExtensionFromManifest(const std::wstring& folderPath, ExtensionEntry& entry);
bool FolderHasExtensionManifest(const std::wstring& folderPath);
bool FolderIsChromeTheme(const std::wstring& folderPath);
std::wstring DetectChromeSpecificManifestFeatures(const std::wstring& folderPath);
void DeleteManagedExtensionFolder(const std::wstring& folderPath);
std::wstring PickExtensionFolderDialog(HWND owner);
