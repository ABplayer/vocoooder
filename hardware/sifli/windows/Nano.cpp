// SPDX-License-Identifier: GPL-2.0-only
// Windows x64 bench utility. Only runs the unmodified, pinned vendor CLI.
#define NOMINMAX
#include <windows.h>
#include <wincrypt.h>
#include <process.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include "images.h"

namespace fs = std::filesystem;
using std::string;

static bool matches(const char *name, const string &expected) {
    std::ifstream f(name, std::ios::binary);
    if (!f) return false;
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return false;
    bool ok = CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash);
    BYTE data[16384], digest[32];
    while (ok && f.read(reinterpret_cast<char *>(data), sizeof data).gcount())
        ok = CryptHashData(hash, data, static_cast<DWORD>(f.gcount()), 0);
    DWORD n = sizeof digest;
    ok = ok && f.eof() && !f.bad() && CryptGetHashParam(hash, HP_HASHVAL, digest, &n, 0) && n == 32;
    if (hash) CryptDestroyHash(hash);
    CryptReleaseContext(provider, 0);
    if (!ok) return false;
    char actual[65];
    for (unsigned i = 0; i < n; ++i) std::snprintf(actual + i*2, 3, "%02x", digest[i]);
    return expected == actual;
}

static bool check_files() {
    for (const auto &i : images) {
        if (!matches(i.name, i.sha)) {
            std::cout << "文件缺失或校验失败，请重新完整解压。\n" << i.name << "\n";
            return false;
        }
    }
    return true;
}

static string ask(const char *prompt) {
    std::cout << prompt << std::flush;
    string answer;
    if (!std::getline(std::cin, answer)) return "0";
    if (!answer.empty() && answer.back() == '\r') answer.pop_back();
    return answer;
}

static string choose_port() {
    std::vector<string> ports;
    std::cout << "\n请选择 Nano 的 CH340 串口。连接前后可比较端口列表。\n";
    for (int i = 1; i <= 256; ++i) {
        string port = "COM"+std::to_string(i);
        char target[1024];
        if (!QueryDosDeviceA(port.c_str(), target, sizeof target)) continue;
        ports.push_back(port);
        std::cout << port << "  ";
    }
    if (ports.empty()) {
        std::cout << "没有发现串口。检查数据线、设备管理器和 CH340 驱动。\n";
        return "";
    }
    string number = ask("\n输入 COM 后的数字，直接回车取消 > ");
    for (const auto &port : ports) if (port == "COM"+number) return port;
    return "";
}

static void backup(const string &port) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char file[96];
    std::snprintf(file, sizeof file, "backup-%04u%02u%02u-%02u%02u%02u-%s.bin",
                  t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, port.c_str());
    if (fs::exists(file)) return;
    std::cout << "正在读取整片 16 MiB NOR，请勿拔线。\n" << std::flush;
    const string spec = string(file)+"@0x12000000:0x01000000";
    const auto rc = _spawnl(_P_WAIT, ".\\sftool.exe", "sftool.exe", "-p", port.c_str(),
                           "-c", "SF32LB52", "-m", "nor", "read_flash", spec.c_str(), nullptr);
    std::error_code ec;
    if (rc || fs::file_size(file, ec) != 16777216 || ec)
        std::cout << "备份失败。若存在不完整文件，请勿用于恢复。\n";
    else std::cout << "已读取 16 MiB，请另存备份，勿公开。\n" << file << "\n";
}

static void flash(const string &port) {
    std::cout << "\n即将覆盖 " << port << " 上的启动表、引导程序和应用。\n"
              << "请先备份，确认实物为 SF32LB52-DevKit-Nano R16N16，断开音箱。\n"
              << "工具不能自动识别板型。N4、Seed3 和其他板型请取消。\n";
#if HAS_BANK
    std::cout << "A1 还会重划 16 MiB NOR 并写入音色，原有文件系统和升级区将失效。\n";
#endif
    if (ask("输入 R16N16 确认写入，其他输入取消 > ") != "R16N16") return;
    if (!check_files()) return;
    const auto rc = _spawnl(_P_WAIT, ".\\sftool.exe", "sftool.exe", "-p", port.c_str(),
        "-c", "SF32LB52", "-m", "nor", "write_flash", "--verify",
        "bootloader/output/bootloader.bin@0x12010000", "output/main.bin@0x12020000",
#if HAS_BANK
        "voice.bin@0x12300000",
#endif
        "ftab.bin@0x12000000", nullptr);
    std::cout << (rc ? "写入或校验失败，检查串口和上方日志。\n" :
        "写入和校验完成。重新上电，确认 LED2 常亮，再进诊断。\n");
}

static string exchange_line(HANDLE h, const string &line) {
    DWORD n = 0;
    string request = line+"\r";
    if (!PurgeComm(h, PURGE_RXCLEAR) ||
        !WriteFile(h, request.data(), DWORD(request.size()), &n, nullptr) || n != request.size())
        return {};
    string text;
    const ULONGLONG until = GetTickCount64()+1500;
    while (GetTickCount64() < until) {
        char buf[512];
        if (!ReadFile(h, buf, sizeof buf, &n, nullptr)) break;
        text.append(buf,n);
        if (!n && !text.empty()) break;
    }
    std::cout << text << "\n";
    return text;
}

static void monitor(const string &port) {
    string path = "\\\\.\\"+port;
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ|GENERIC_WRITE, 0, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::cout << "无法打开串口，请关闭其他串口软件。\n";
        return;
    }
    DCB settings{};
    settings.DCBlength = sizeof settings;
    settings.BaudRate = 1000000;
    settings.fBinary = TRUE;
    settings.ByteSize = 8;
    settings.Parity = NOPARITY;
    settings.StopBits = ONESTOPBIT;
    settings.fRtsControl = RTS_CONTROL_DISABLE;
    settings.fDtrControl = DTR_CONTROL_DISABLE;
    COMMTIMEOUTS timeout{10,0,120,0,300};
    if (!SetCommState(h,&settings) || !SetCommTimeouts(h,&timeout)) {
        std::cout << "串口不支持 1000000 8N1 或配置失败。\n";
        CloseHandle(h);
        return;
    }
    std::cout << "等待板子就绪。若打开串口时复位，请留意 LED2。\n" << std::flush;
    Sleep(1800);
    for (;;) {
        if (exchange_line(h,"voco").find("rx=")==string::npos)
            std::cout << "未读到状态。请检查端口、供电、固件和 RTS 设置。\n";
        string option = ask("[1] 刷新  [2] 17 次自检（会发声）  [3] 停止自检  [4] 回首片  [5] 清峰值与超时  [0] 返回 > ");
        if (option=="0") break;
        if (option=="2") {
            if (ask("调低监听音量，输入 Y 开始 8.5 秒自检 > ")=="Y")
                exchange_line(h,"voco demo");
        } else if (option=="3") exchange_line(h,"voco stop");
        else if (option=="4") exchange_line(h,"voco home");
        else if (option=="5") exchange_line(h,"voco clear");
        Sleep(80);
    }
    CloseHandle(h);
}

int main(int argc, char **argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleTitleW(L"Vocoooder / SF32LB52 Nano R16N16");
    try {
        wchar_t path[32768];
        DWORD length = GetModuleFileNameW(nullptr, path, 32768);
        if (!length || length >= 32768) return 2;
        fs::current_path(fs::path(path).parent_path());
        std::cout << "Vocoooder  " << build_version << "  /  Nano R16N16  /  48 kHz\n";
        if (!check_files()) {
            if (argc == 1) ask("回车退出");
            return 1;
        }
        std::cout << "固件和工具文件校验通过。\n";
        if (argc == 2 && string(argv[1]) == "--check") return 0;
        if (argc != 1) return 2;
        for (;;) {
            string option = ask("\n[1] 备份原板  [2] 写入固件  [3] 诊断和自检  [0] 退出 > ");
            if (option=="0") return 0;
            if (option!="1" && option!="2" && option!="3") continue;
            const auto port = choose_port();
            if (port.empty()) continue;
            if (option=="1") backup(port);
            if (option=="2") flash(port);
            if (option=="3") monitor(port);
        }
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 2;
    }
}
