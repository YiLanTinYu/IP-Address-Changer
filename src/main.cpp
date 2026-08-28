#include "app_version.h"
#include "logger.h"
#include "network.h"
#include "resource.h"
#include "settings.h"

#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

constexpr wchar_t kWindowClass[] = L"IpAddressChangerMainWindow";
constexpr wchar_t kAppTitle[] = L"IP地址修改器";

constexpr COLORREF kBackground = RGB(242, 246, 251);
constexpr COLORREF kCard = RGB(255, 255, 255);
constexpr COLORREF kPrimary = RGB(20, 102, 204);
constexpr COLORREF kPrimaryDark = RGB(12, 76, 156);
constexpr COLORREF kText = RGB(30, 41, 59);
constexpr COLORREF kMuted = RGB(100, 116, 139);
constexpr COLORREF kBorder = RGB(214, 224, 236);
constexpr COLORREF kWarning = RGB(255, 247, 214);
constexpr COLORREF kDanger = RGB(190, 45, 55);

enum ControlId {
    ID_ADAPTER = 1001,
    ID_REFRESH,
    ID_PROFILE,
    ID_PROFILE_LOAD,
    ID_PROFILE_SAVE,
    ID_PROFILE_DELETE,
    ID_IPV4_ADDRESS,
    ID_IPV4_MASK,
    ID_IPV4_GATEWAY,
    ID_IPV4_DNS1,
    ID_IPV4_DNS2,
    ID_IPV4_APPLY,
    ID_IPV6_ADDRESS,
    ID_IPV6_PREFIX,
    ID_IPV6_GATEWAY,
    ID_IPV6_DNS1,
    ID_IPV6_DNS2,
    ID_IPV6_APPLY,
    ID_STATUS,
    ID_ADMIN_WARNING,
    ID_ADAPTER_DETAIL,
    ID_APP_INFO
};

HINSTANCE gInstance = nullptr;
HWND gMainWindow = nullptr;
HFONT gFont = nullptr;
HFONT gTitleFont = nullptr;
HFONT gSectionFont = nullptr;
HBRUSH gBackgroundBrush = nullptr;
HBRUSH gCardBrush = nullptr;
HBRUSH gWarningBrush = nullptr;
std::vector<AdapterInfo> gAdapters;
std::vector<SavedProfile> gProfiles;
bool gIsAdmin = false;

HWND GetControl(int id) {
    return GetDlgItem(gMainWindow, id);
}

std::wstring GetText(int id) {
    HWND control = GetControl(id);
    const int length = GetWindowTextLengthW(control);
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    GetWindowTextW(control, text.data(), length + 1);
    text.resize(static_cast<size_t>(length));
    return text;
}

void SetText(int id, const std::wstring& text) {
    SetWindowTextW(GetControl(id), text.c_str());
}

void SetStatus(const std::wstring& text, bool error = false) {
    HWND status = GetControl(ID_STATUS);
    SetWindowTextW(status, text.c_str());
    SetWindowLongPtrW(status, GWLP_USERDATA,
                      static_cast<LONG_PTR>(error ? 1 : 0));
    InvalidateRect(status, nullptr, TRUE);
}

HWND MakeControl(const wchar_t* className, const wchar_t* text, DWORD style,
                 int x, int y, int width, int height, int id,
                 DWORD exStyle = 0) {
    HWND control = CreateWindowExW(
        exStyle, className, text, WS_CHILD | WS_VISIBLE | style,
        x, y, width, height, gMainWindow,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), gInstance, nullptr);
    if (control && gFont) SendMessageW(control, WM_SETFONT,
                                       reinterpret_cast<WPARAM>(gFont), TRUE);
    return control;
}

HWND MakeLabel(const wchar_t* text, int x, int y, int width, int height,
               int id = 0) {
    return MakeControl(WC_STATICW, text,
                       SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX,
                       x, y, width, height, id);
}

HWND MakeEdit(int id, int x, int y, int width, const wchar_t* cue) {
    HWND edit = MakeControl(WC_EDITW, L"",
        WS_TABSTOP | ES_AUTOHSCROLL, x, y, width, 32, id,
        WS_EX_CLIENTEDGE);
    SendMessageW(edit, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(cue));
    SendMessageW(edit, EM_SETLIMITTEXT, 64, 0);
    return edit;
}

HWND MakeButton(const wchar_t* text, int id, int x, int y, int width,
                int height = 34) {
    return MakeControl(WC_BUTTONW, text,
        WS_TABSTOP | BS_OWNERDRAW, x, y, width, height, id);
}

void DrawRoundedCard(HDC dc, const RECT& rect) {
    HPEN pen = CreatePen(PS_SOLID, 1, kBorder);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, gCardBrush);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, 14, 14);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void CreateUi() {
    HWND title = MakeLabel(L"IP地址修改器", 28, 18, 360, 38);
    SendMessageW(title, WM_SETFONT,
                 reinterpret_cast<WPARAM>(gTitleFont), TRUE);

    MakeLabel(L"选择物理网卡并分别配置 IPv4 与 IPv6", 29, 57, 500, 22);

    MakeControl(
        WC_STATICW,
        L"版本 " IP_CHANGER_VERSION_WSTRING
        L"  ·  作者：" IP_CHANGER_AUTHOR_WSTRING,
        SS_RIGHT | SS_CENTERIMAGE | SS_NOPREFIX,
        650, 28, 325, 28, ID_APP_INFO);

    MakeLabel(L"物理网卡", 38, 102, 90, 30);
    MakeControl(WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWNLIST |
        WS_VSCROLL, 128, 101, 535, 300, ID_ADAPTER);
    MakeButton(L"刷新", ID_REFRESH, 676, 100, 82);
    HWND adapterDetail =
        MakeLabel(L"", 128, 137, 840, 24, ID_ADAPTER_DETAIL);
    SetWindowLongPtrW(adapterDetail, GWL_STYLE,
        GetWindowLongPtrW(adapterDetail, GWL_STYLE) | SS_ENDELLIPSIS);

    MakeLabel(L"配置方案", 38, 178, 90, 30);
    MakeControl(WC_COMBOBOXW, L"", WS_TABSTOP | CBS_DROPDOWN |
        WS_VSCROLL | CBS_AUTOHSCROLL, 128, 177, 350, 300, ID_PROFILE);
    MakeButton(L"加载", ID_PROFILE_LOAD, 490, 176, 78);
    MakeButton(L"保存", ID_PROFILE_SAVE, 578, 176, 78);
    MakeButton(L"删除", ID_PROFILE_DELETE, 666, 176, 78);
    MakeLabel(L"方案不保存具体 IP 地址", 760, 178, 220, 28);

    HWND ipv4Title = MakeLabel(L"IPv4 静态配置", 44, 237, 210, 30);
    SendMessageW(ipv4Title, WM_SETFONT,
                 reinterpret_cast<WPARAM>(gSectionFont), TRUE);
    MakeLabel(L"IPv4 地址", 48, 279, 100, 32);
    MakeEdit(ID_IPV4_ADDRESS, 150, 279, 315, L"例如 192.168.1.100");
    MakeLabel(L"子网掩码", 48, 323, 100, 32);
    MakeEdit(ID_IPV4_MASK, 150, 323, 315, L"例如 255.255.255.0");
    MakeLabel(L"默认网关", 48, 367, 100, 32);
    MakeEdit(ID_IPV4_GATEWAY, 150, 367, 315, L"可以留空");
    MakeLabel(L"首选 DNS", 48, 411, 100, 32);
    MakeEdit(ID_IPV4_DNS1, 150, 411, 315, L"可以留空（不配置 DNS）");
    MakeLabel(L"备用 DNS", 48, 455, 100, 32);
    MakeEdit(ID_IPV4_DNS2, 150, 455, 315, L"可以留空");
    MakeButton(L"应用 IPv4 配置", ID_IPV4_APPLY, 150, 509, 315, 40);

    HWND ipv6Title = MakeLabel(L"IPv6 静态配置", 554, 237, 210, 30);
    SendMessageW(ipv6Title, WM_SETFONT,
                 reinterpret_cast<WPARAM>(gSectionFont), TRUE);
    MakeLabel(L"IPv6 地址", 558, 279, 100, 32);
    MakeEdit(ID_IPV6_ADDRESS, 660, 279, 315, L"例如 2001:db8::100");
    MakeLabel(L"前缀长度", 558, 323, 100, 32);
    MakeEdit(ID_IPV6_PREFIX, 660, 323, 315, L"例如 64");
    MakeLabel(L"默认网关", 558, 367, 100, 32);
    MakeEdit(ID_IPV6_GATEWAY, 660, 367, 315, L"可以留空");
    MakeLabel(L"首选 DNS", 558, 411, 100, 32);
    MakeEdit(ID_IPV6_DNS1, 660, 411, 315, L"可以留空（不配置 DNS）");
    MakeLabel(L"备用 DNS", 558, 455, 100, 32);
    MakeEdit(ID_IPV6_DNS2, 660, 455, 315, L"可以留空");
    MakeButton(L"应用 IPv6 配置", ID_IPV6_APPLY, 660, 509, 315, 40);

    HWND warning = MakeLabel(
        L"当前未以管理员身份运行。请退出程序，然后右键单击程序，选择“以管理员身份运行”。",
        38, 583, 940, 40, ID_ADMIN_WARNING);
    ShowWindow(warning, gIsAdmin ? SW_HIDE : SW_SHOW);

    MakeLabel(L"就绪", 38, gIsAdmin ? 590 : 635, 940, 28, ID_STATUS);
    EnableWindow(GetControl(ID_IPV4_APPLY), gIsAdmin);
    EnableWindow(GetControl(ID_IPV6_APPLY), gIsAdmin);
}

void LoadProfilesIntoCombo() {
    gProfiles = LoadProfiles();
    HWND combo = GetControl(ID_PROFILE);
    const std::wstring current = GetText(ID_PROFILE);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const auto& profile : gProfiles) {
        SendMessageW(combo, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(profile.name.c_str()));
    }
    if (!current.empty()) SetWindowTextW(combo, current.c_str());
}

void PopulateAdapterFields(int selection) {
    if (selection < 0 || static_cast<size_t>(selection) >= gAdapters.size()) return;
    const AdapterInfo& adapter = gAdapters[static_cast<size_t>(selection)];
    SetText(ID_ADAPTER_DETAIL,
        adapter.description + L"  ·  " + adapter.status +
        L"  ·  IPv4索引 " + std::to_wstring(adapter.ipv4Index) +
        L" / IPv6索引 " + std::to_wstring(adapter.ipv6Index));
    SetText(ID_IPV4_ADDRESS, adapter.ipv4Address);
    SetText(ID_IPV4_MASK, adapter.ipv4Mask);
    SetText(ID_IPV4_GATEWAY, adapter.ipv4Gateway);
    SetText(ID_IPV4_DNS1, adapter.ipv4DnsPrimary);
    SetText(ID_IPV4_DNS2, adapter.ipv4DnsSecondary);
    SetText(ID_IPV6_ADDRESS, adapter.ipv6Address);
    SetText(ID_IPV6_PREFIX,
            adapter.ipv6Prefix.empty() ? L"64" : adapter.ipv6Prefix);
    SetText(ID_IPV6_GATEWAY, adapter.ipv6Gateway);
    SetText(ID_IPV6_DNS1, adapter.ipv6DnsPrimary);
    SetText(ID_IPV6_DNS2, adapter.ipv6DnsSecondary);
    SetStatus(L"已读取网卡“" + adapter.name + L"”的当前配置。");
}

void RefreshAdapters(ULONG preferredIndex = 0) {
    std::wstring error;
    const auto adapters = EnumeratePhysicalAdapters(error);
    HWND combo = GetControl(ID_ADAPTER);
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    gAdapters = adapters;
    int selection = -1;
    for (size_t i = 0; i < gAdapters.size(); ++i) {
        const AdapterInfo& adapter = gAdapters[i];
        const std::wstring label =
            adapter.name + L"  [" + adapter.status + L"]";
        SendMessageW(combo, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(label.c_str()));
        if (preferredIndex &&
            (adapter.ipv4Index == preferredIndex ||
             adapter.ipv6Index == preferredIndex)) {
            selection = static_cast<int>(i);
        }
    }
    if (!error.empty()) {
        SetStatus(error, true);
        LogApplicationEvent(L"刷新网卡失败", error);
        return;
    }
    if (gAdapters.empty()) {
        SetStatus(L"没有检测到物理有线或无线网卡。", true);
        SetText(ID_ADAPTER_DETAIL, L"");
        return;
    }
    if (selection < 0) selection = 0;
    SendMessageW(combo, CB_SETCURSEL, selection, 0);
    PopulateAdapterFields(selection);
}

int SelectedAdapterIndex() {
    return static_cast<int>(
        SendMessageW(GetControl(ID_ADAPTER), CB_GETCURSEL, 0, 0));
}

bool RequireAdapter(AdapterInfo*& adapter) {
    const int selection = SelectedAdapterIndex();
    if (selection < 0 || static_cast<size_t>(selection) >= gAdapters.size()) {
        SetStatus(L"请先选择物理网卡。", true);
        MessageBoxW(gMainWindow, L"请先选择物理网卡。", kAppTitle,
                    MB_OK | MB_ICONWARNING);
        return false;
    }
    adapter = &gAdapters[static_cast<size_t>(selection)];
    return true;
}

void ApplyIPv4() {
    if (!gIsAdmin) {
        MessageBoxW(gMainWindow,
            L"请退出程序，然后右键单击程序并选择“以管理员身份运行”。",
            kAppTitle, MB_OK | MB_ICONWARNING);
        return;
    }
    AdapterInfo* adapter = nullptr;
    if (!RequireAdapter(adapter)) return;
    IPv4Config config{
        GetText(ID_IPV4_ADDRESS), GetText(ID_IPV4_MASK),
        GetText(ID_IPV4_GATEWAY), GetText(ID_IPV4_DNS1),
        GetText(ID_IPV4_DNS2)};
    std::wstring error;
    if (!ValidateIPv4Config(config, error)) {
        SetStatus(error, true);
        MessageBoxW(gMainWindow, error.c_str(), L"输入检查",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring confirmation =
        L"确定要修改网卡“" + adapter->name + L"”的 IPv4 配置吗？\r\n\r\n"
        L"IP：" + config.address + L"\r\n掩码：" + config.mask +
        L"\r\n网关：" + (config.gateway.empty() ? L"无" : config.gateway) +
        L"\r\nDNS：" + (config.dnsPrimary.empty() ? L"无" : config.dnsPrimary) +
        (config.dnsSecondary.empty() ? L"" : L"、" + config.dnsSecondary);
    if (MessageBoxW(gMainWindow, confirmation.c_str(), L"确认应用 IPv4",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    SetStatus(L"正在应用 IPv4 配置，请稍候……");
    EnableWindow(GetControl(ID_IPV4_APPLY), FALSE);
    const ApplyResult result = ApplyIPv4Config(*adapter, config);
    EnableWindow(GetControl(ID_IPV4_APPLY), TRUE);
    LogIPv4Apply(*adapter, config, result);
    SetStatus(result.message, !result.success);
    MessageBoxW(gMainWindow,
        (result.message + L"\r\n\r\n" + result.detail).c_str(),
        result.success ? L"IPv4 配置完成" : L"IPv4 配置失败",
        MB_OK | (result.success ? MB_ICONINFORMATION : MB_ICONERROR));
    RefreshAdapters(adapter->ipv4Index);
}

bool ParsePrefix(const std::wstring& value, unsigned& prefix) {
    if (value.empty()) return false;
    wchar_t* end = nullptr;
    const unsigned long parsed = wcstoul(value.c_str(), &end, 10);
    if (!end || *end != L'\0' || parsed > 128) return false;
    prefix = static_cast<unsigned>(parsed);
    return true;
}

void ApplyIPv6() {
    if (!gIsAdmin) {
        MessageBoxW(gMainWindow,
            L"请退出程序，然后右键单击程序并选择“以管理员身份运行”。",
            kAppTitle, MB_OK | MB_ICONWARNING);
        return;
    }
    AdapterInfo* adapter = nullptr;
    if (!RequireAdapter(adapter)) return;
    IPv6Config config;
    config.address = GetText(ID_IPV6_ADDRESS);
    if (!ParsePrefix(GetText(ID_IPV6_PREFIX), config.prefixLength)) {
        const std::wstring error = L"IPv6 前缀长度必须是 0 到 128 的整数。";
        SetStatus(error, true);
        MessageBoxW(gMainWindow, error.c_str(), L"输入检查",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    config.gateway = GetText(ID_IPV6_GATEWAY);
    config.dnsPrimary = GetText(ID_IPV6_DNS1);
    config.dnsSecondary = GetText(ID_IPV6_DNS2);
    std::wstring error;
    if (!ValidateIPv6Config(config, error)) {
        SetStatus(error, true);
        MessageBoxW(gMainWindow, error.c_str(), L"输入检查",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring confirmation =
        L"确定要修改网卡“" + adapter->name + L"”的 IPv6 配置吗？\r\n\r\n"
        L"IP：" + config.address + L"/" +
        std::to_wstring(config.prefixLength) +
        L"\r\n网关：" + (config.gateway.empty() ? L"无" : config.gateway) +
        L"\r\nDNS：" + (config.dnsPrimary.empty() ? L"无" : config.dnsPrimary) +
        (config.dnsSecondary.empty() ? L"" : L"、" + config.dnsSecondary) +
        L"\r\n\r\n软件会关闭该网卡的 IPv6 自动地址配置，并移除旧的全局 IPv6 地址。";
    if (MessageBoxW(gMainWindow, confirmation.c_str(), L"确认应用 IPv6",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return;
    }
    SetStatus(L"正在应用 IPv6 配置，请稍候……");
    EnableWindow(GetControl(ID_IPV6_APPLY), FALSE);
    const ApplyResult result = ApplyIPv6Config(*adapter, config);
    EnableWindow(GetControl(ID_IPV6_APPLY), TRUE);
    LogIPv6Apply(*adapter, config, result);
    SetStatus(result.message, !result.success);
    MessageBoxW(gMainWindow,
        (result.message + L"\r\n\r\n" + result.detail).c_str(),
        result.success ? L"IPv6 配置完成" : L"IPv6 配置失败",
        MB_OK | (result.success ? MB_ICONINFORMATION : MB_ICONERROR));
    RefreshAdapters(adapter->ipv6Index);
}

SavedProfile CurrentProfile() {
    SavedProfile profile;
    profile.name = GetText(ID_PROFILE);
    profile.ipv4Mask = GetText(ID_IPV4_MASK);
    profile.ipv4Gateway = GetText(ID_IPV4_GATEWAY);
    profile.ipv4DnsPrimary = GetText(ID_IPV4_DNS1);
    profile.ipv4DnsSecondary = GetText(ID_IPV4_DNS2);
    profile.ipv6Prefix = GetText(ID_IPV6_PREFIX);
    profile.ipv6Gateway = GetText(ID_IPV6_GATEWAY);
    profile.ipv6DnsPrimary = GetText(ID_IPV6_DNS1);
    profile.ipv6DnsSecondary = GetText(ID_IPV6_DNS2);
    return profile;
}

void SaveCurrentProfile() {
    SavedProfile profile = CurrentProfile();
    std::wstring error;
    if (!SaveProfile(profile, error)) {
        SetStatus(error, true);
        MessageBoxW(gMainWindow, error.c_str(), L"保存配置方案",
                    MB_OK | MB_ICONERROR);
        return;
    }
    LoadProfilesIntoCombo();
    SetText(ID_PROFILE, profile.name);
    SetStatus(L"配置方案“" + profile.name + L"”已保存。");
    LogApplicationEvent(L"保存配置方案", profile.name);
}

void LoadSelectedProfile() {
    const std::wstring name = GetText(ID_PROFILE);
    const auto found = std::find_if(
        gProfiles.begin(), gProfiles.end(), [&](const SavedProfile& profile) {
            return _wcsicmp(profile.name.c_str(), name.c_str()) == 0;
        });
    if (found == gProfiles.end()) {
        MessageBoxW(gMainWindow, L"请从列表中选择一个已有配置方案。",
                    L"加载配置方案", MB_OK | MB_ICONWARNING);
        return;
    }
    SetText(ID_IPV4_MASK, found->ipv4Mask);
    SetText(ID_IPV4_GATEWAY, found->ipv4Gateway);
    SetText(ID_IPV4_DNS1, found->ipv4DnsPrimary);
    SetText(ID_IPV4_DNS2, found->ipv4DnsSecondary);
    SetText(ID_IPV6_PREFIX, found->ipv6Prefix);
    SetText(ID_IPV6_GATEWAY, found->ipv6Gateway);
    SetText(ID_IPV6_DNS1, found->ipv6DnsPrimary);
    SetText(ID_IPV6_DNS2, found->ipv6DnsSecondary);
    SetStatus(L"已加载配置方案“" + found->name +
              L"”；IP 地址仍保留当前输入值。");
    LogApplicationEvent(L"加载配置方案", found->name);
}

void DeleteSelectedProfile() {
    const std::wstring name = GetText(ID_PROFILE);
    if (name.empty()) {
        MessageBoxW(gMainWindow, L"请先选择要删除的配置方案。",
                    L"删除配置方案", MB_OK | MB_ICONWARNING);
        return;
    }
    if (MessageBoxW(gMainWindow,
        (L"确定删除配置方案“" + name + L"”吗？").c_str(),
        L"删除配置方案", MB_YESNO | MB_ICONQUESTION |
        MB_DEFBUTTON2) != IDYES) return;
    std::wstring error;
    if (!DeleteProfile(name, error)) {
        MessageBoxW(gMainWindow, error.c_str(), L"删除配置方案",
                    MB_OK | MB_ICONERROR);
        return;
    }
    SetText(ID_PROFILE, L"");
    LoadProfilesIntoCombo();
    SetStatus(L"配置方案“" + name + L"”已删除。");
    LogApplicationEvent(L"删除配置方案", name);
}

void DrawButton(const DRAWITEMSTRUCT* item) {
    wchar_t text[128] = {};
    GetWindowTextW(item->hwndItem, text, static_cast<int>(std::size(text)));
    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
    const bool pressed = (item->itemState & ODS_SELECTED) != 0;
    const bool primary =
        item->CtlID == ID_IPV4_APPLY || item->CtlID == ID_IPV6_APPLY;
    const bool danger = item->CtlID == ID_PROFILE_DELETE;
    COLORREF background = RGB(232, 239, 247);
    COLORREF foreground = kText;
    if (primary) {
        background = pressed ? kPrimaryDark : kPrimary;
        foreground = RGB(255, 255, 255);
    } else if (danger) {
        background = pressed ? RGB(230, 221, 223) : RGB(249, 235, 237);
        foreground = kDanger;
    } else if (pressed) {
        background = RGB(211, 223, 236);
    }
    if (disabled) {
        background = RGB(225, 229, 234);
        foreground = RGB(145, 153, 163);
    }
    HBRUSH brush = CreateSolidBrush(background);
    HPEN pen = CreatePen(PS_SOLID, 1, primary ? background : kBorder);
    HGDIOBJ oldBrush = SelectObject(item->hDC, brush);
    HGDIOBJ oldPen = SelectObject(item->hDC, pen);
    RoundRect(item->hDC, item->rcItem.left, item->rcItem.top,
              item->rcItem.right, item->rcItem.bottom, 8, 8);
    SelectObject(item->hDC, oldBrush);
    SelectObject(item->hDC, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, foreground);
    SelectObject(item->hDC, gFont);
    RECT textRect = item->rcItem;
    DrawTextW(item->hDC, text, -1, &textRect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (item->itemState & ODS_FOCUS) {
        RECT focus = item->rcItem;
        InflateRect(&focus, -4, -4);
        DrawFocusRect(item->hDC, &focus);
    }
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam,
                            LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            gMainWindow = window;
            CreateUi();
            LoadProfilesIntoCombo();
            RefreshAdapters();
            if (!gIsAdmin) {
                SetStatus(L"只读模式：请以管理员身份运行后再修改配置。", true);
            }
            return 0;

        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int notification = HIWORD(wParam);
            if (id == ID_ADAPTER && notification == CBN_SELCHANGE) {
                PopulateAdapterFields(SelectedAdapterIndex());
            } else if (id == ID_REFRESH && notification == BN_CLICKED) {
                RefreshAdapters();
            } else if (id == ID_PROFILE_LOAD && notification == BN_CLICKED) {
                LoadSelectedProfile();
            } else if (id == ID_PROFILE_SAVE && notification == BN_CLICKED) {
                SaveCurrentProfile();
            } else if (id == ID_PROFILE_DELETE && notification == BN_CLICKED) {
                DeleteSelectedProfile();
            } else if (id == ID_IPV4_APPLY && notification == BN_CLICKED) {
                ApplyIPv4();
            } else if (id == ID_IPV6_APPLY && notification == BN_CLICKED) {
                ApplyIPv6();
            }
            return 0;
        }

        case WM_DRAWITEM:
            DrawButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            HWND control = reinterpret_cast<HWND>(lParam);
            const int id = GetDlgCtrlID(control);
            if (id == ID_ADMIN_WARNING) {
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, kWarning);
                SetTextColor(dc, RGB(120, 72, 0));
                return reinterpret_cast<LRESULT>(gWarningBrush);
            }
            if (id == ID_STATUS) {
                const bool error = GetWindowLongPtrW(control, GWLP_USERDATA) != 0;
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, kBackground);
                SetTextColor(dc, error ? kDanger : kMuted);
                return reinterpret_cast<LRESULT>(gBackgroundBrush);
            }
            if (id == ID_APP_INFO) {
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, kBackground);
                SetTextColor(dc, kMuted);
                return reinterpret_cast<LRESULT>(gBackgroundBrush);
            }
            if (id == ID_ADAPTER_DETAIL) {
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, kCard);
                SetTextColor(dc, kMuted);
                return reinterpret_cast<LRESULT>(gCardBrush);
            }
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, kText);
            return reinterpret_cast<LRESULT>(GetStockObject(HOLLOW_BRUSH));
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, kCard);
            SetTextColor(dc, kText);
            return reinterpret_cast<LRESULT>(gCardBrush);
        }

        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            RECT client{};
            GetClientRect(window, &client);
            FillRect(dc, &client, gBackgroundBrush);
            const RECT topCard{24, 88, 1000, 219};
            const RECT ipv4Card{24, 226, 495, 568};
            const RECT ipv6Card{534, 226, 1000, 568};
            DrawRoundedCard(dc, topCard);
            DrawRoundedCard(dc, ipv4Card);
            DrawRoundedCard(dc, ipv6Card);
            if (!gIsAdmin) {
                RECT warning{24, 576, 1000, 630};
                HGDIOBJ oldBrush = SelectObject(dc, gWarningBrush);
                HPEN pen = CreatePen(PS_SOLID, 1, RGB(239, 205, 112));
                HGDIOBJ oldPen = SelectObject(dc, pen);
                RoundRect(dc, warning.left, warning.top, warning.right,
                          warning.bottom, 10, 10);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                DeleteObject(pen);
            }
            EndPaint(window, &paint);
            return 0;
        }

        case WM_CLOSE:
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            LogApplicationEvent(L"程序退出", L"");
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HFONT CreateUiFont(int pointSize, int weight = FW_NORMAL) {
    HDC dc = GetDC(nullptr);
    const int height = -MulDiv(pointSize, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(nullptr, dc);
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int showCommand) {
    gInstance = instance;
    SetProcessDPIAware();

    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&controls);

    gFont = CreateUiFont(10);
    gTitleFont = CreateUiFont(18, FW_SEMIBOLD);
    gSectionFont = CreateUiFont(12, FW_SEMIBOLD);
    gBackgroundBrush = CreateSolidBrush(kBackground);
    gCardBrush = CreateSolidBrush(kCard);
    gWarningBrush = CreateSolidBrush(kWarning);
    gIsAdmin = IsRunningAsAdministrator();
    InitializeLogger();

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = gBackgroundBrush;
    windowClass.lpszClassName = kWindowClass;
    windowClass.hIconSm = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    if (!RegisterClassExW(&windowClass)) return 1;

    RECT windowRect{0, 0, 1024, gIsAdmin ? 665 : 710};
    AdjustWindowRectEx(&windowRect, WS_OVERLAPPED | WS_CAPTION |
        WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0);
    const int width = windowRect.right - windowRect.left;
    const int height = windowRect.bottom - windowRect.top;
    const int x = std::max(0, (GetSystemMetrics(SM_CXSCREEN) - width) / 2);
    const int y = std::max(0, (GetSystemMetrics(SM_CYSCREEN) - height) / 2);

    HWND window = CreateWindowExW(
        0, kWindowClass, kAppTitle,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        x, y, width, height, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;

    ShowWindow(window, showCommand);
    UpdateWindow(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    DeleteObject(gFont);
    DeleteObject(gTitleFont);
    DeleteObject(gSectionFont);
    DeleteObject(gBackgroundBrush);
    DeleteObject(gCardBrush);
    DeleteObject(gWarningBrush);
    return static_cast<int>(message.wParam);
}
