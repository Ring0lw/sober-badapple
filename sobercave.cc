// sobercave.cc
// Made by Ring0 at 2026-12-22
// Updated at 2026-12-23

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <elf.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <linux/input-event-codes.h>
#include <optional>
#include <string>
#include <string_view>
#include <sys/uio.h>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace RBX {

enum MessageType : uint32_t {
    MessageOutput = 0,
    MessageInfo = 1,
    MessageWarning = 2,
    MessageError = 3,
};

namespace StandardOut {
    inline constexpr uintptr_t printf = 0x20738CA; // call after the lea of Current identity is %d
} // namespace StandardOut

namespace TaskScheduler {
    inline constexpr uintptr_t singleton = 0x7ABF738; // 2.750.2046
} // namespace TaskScheduler

namespace NativeGLInterface {
    inline constexpr uintptr_t nativePassKeyEvent = 0x2CFBD11; // exported as Java_com_roblox_engine_jni_NativeGLInterface_nativePassKeyEvent
} // namespace NativeGLInterface

struct JobRef {
    uintptr_t Job;
    uintptr_t Control;
};

struct JobList {
    uint8_t _pad0[0xD0];
    uintptr_t Begin;
    uintptr_t End;
};
static_assert(offsetof(JobList, Begin) == 0xD0);

struct Job {
    uintptr_t VTable;
    uint8_t _pad0[0x10];
    char Name[24];
};
static_assert(offsetof(Job, Name) == 0x18);

} // namespace RBX

static constexpr std::array<uint8_t, 18> PRINTF_HEAD = { 0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x53, 0x48, 0x81, 0xEC, 0x50, 0x01, 0x00, 0x00, 0x89, 0xFB, 0x84, 0xC0 };
static constexpr std::string_view HEARTBEAT = "\x12Heartbeat"; // libc++ short string so the first byte is 9 << 1
static constexpr size_t MIN_IMAGE = 64u << 20;
static constexpr size_t MAX_JOBS = 256;
static constexpr size_t RTTI_SLOTS = 2;
static constexpr size_t STEP_SLOT = 9;
static constexpr auto PATIENCE = std::chrono::seconds(5);
static constexpr size_t TEXT_ROOM = 64u << 10;
static constexpr auto COOLDOWN = std::chrono::milliseconds(300);

struct Payload {
    uintptr_t Step;
    uintptr_t Function;
    std::array<uint64_t, 6> Args;
    uint64_t Result;
    uint32_t Armed;
    uint32_t Done;
    char Format[16];
    std::array<uintptr_t, 40> VTable;
};
static_assert(offsetof(Payload, Function) == 8);
static_assert(offsetof(Payload, Args) == 16);
static_assert(offsetof(Payload, Result) == 64);
static_assert(offsetof(Payload, Armed) == 72);
static_assert(offsetof(Payload, Done) == 76);

asm(R"(
.pushsection .rodata
.intel_syntax noprefix
.balign 16
ridestub:
    push rbp
    mov rbp, rsp
    push rdi
    push rsi
    push rdx
    push rcx
    push r8
    push r9
    sub rsp, 0x40
    movups [rsp], xmm0
    movups [rsp + 0x10], xmm1
    movups [rsp + 0x20], xmm2
    movups [rsp + 0x30], xmm3
    xor eax, eax
    xchg dword ptr [rip + ridepayload + 72], eax
    test eax, eax
    jz 1f
    mov rdi, qword ptr [rip + ridepayload + 16]
    mov rsi, qword ptr [rip + ridepayload + 24]
    mov rdx, qword ptr [rip + ridepayload + 32]
    mov rcx, qword ptr [rip + ridepayload + 40]
    mov r8, qword ptr [rip + ridepayload + 48]
    mov r9, qword ptr [rip + ridepayload + 56]
    xor eax, eax
    call qword ptr [rip + ridepayload + 8]
    mov qword ptr [rip + ridepayload + 64], rax
    mov dword ptr [rip + ridepayload + 76], 1
1:
    movups xmm0, [rsp]
    movups xmm1, [rsp + 0x10]
    movups xmm2, [rsp + 0x20]
    movups xmm3, [rsp + 0x30]
    add rsp, 0x40
    pop r9
    pop r8
    pop rcx
    pop rdx
    pop rsi
    pop rdi
    pop rbp
    jmp qword ptr [rip + ridepayload]
.balign 16
ridepayload:
.att_syntax prefix
.popsection
)");

extern "C" const uint8_t ridestub[] __attribute__((visibility("hidden")));
extern "C" const uint8_t ridepayload[] __attribute__((visibility("hidden")));

struct Target {
    pid_t Pid = 0;
    uintptr_t Base = 0;
    uintptr_t End = 0;
};

struct Region {
    uintptr_t Start = 0;
    uintptr_t End = 0;
};

struct Ride {
    pid_t Pid = 0;
    uintptr_t Job = 0;
    uintptr_t VTable = 0;
    uintptr_t Fake = 0;
    uintptr_t Cave = 0;
    uintptr_t Mailbox = 0;
    size_t Size = 0;
    bool Stuck = false;
};

static volatile std::sig_atomic_t g_enough = 0;

static bool peek(pid_t pid, uintptr_t at, void* out, size_t size) {
    const iovec here{ out, size };
    const iovec there{ reinterpret_cast<void*>(at), size };
    return process_vm_readv(pid, &here, 1, &there, 1, 0) == static_cast<ssize_t>(size);
}

static bool poke(pid_t pid, uintptr_t at, const void* data, size_t size) {
    const iovec here{ const_cast<void*>(data), size };
    const iovec there{ reinterpret_cast<void*>(at), size };
    return process_vm_writev(pid, &here, 1, &there, 1, 0) == static_cast<ssize_t>(size);
}

static std::optional<Target> huntsober() {
    for (const fs::directory_entry& entry : fs::directory_iterator("/proc")) {
        const std::string name = entry.path().filename();
        if (name.find_first_not_of("0123456789") != std::string::npos) continue;
        std::error_code error;
        if (!fs::read_symlink(entry.path() / "exe", error).string().ends_with("/sober")) continue;
        std::ifstream maps(entry.path() / "maps");
        for (std::string line; std::getline(maps, line);) {
            Region region;
            char perms[5]{};
            if (std::sscanf(line.c_str(), "%lx-%lx %4s", &region.Start, &region.End, perms) != 3) continue;
            if (std::string_view(perms) == "r-xp" && region.End - region.Start > MIN_IMAGE && line.contains("/memfd:")) return Target{ std::stoi(name), region.Start, region.End };
        }
    }
    return std::nullopt;
}

static uintptr_t huntheartbeat(const Target& target) {
    uintptr_t scheduler = 0;
    RBX::JobList list{};
    if (!peek(target.Pid, target.Base + RBX::TaskScheduler::singleton, &scheduler, sizeof scheduler)) return 0;
    if (!peek(target.Pid, scheduler + offsetof(RBX::JobList, Begin), &list.Begin, sizeof list.Begin + sizeof list.End)) return 0;
    if (list.End <= list.Begin) return 0;
    std::vector<RBX::JobRef> jobs(std::min((list.End - list.Begin) / sizeof(RBX::JobRef), MAX_JOBS));
    if (!peek(target.Pid, list.Begin, jobs.data(), jobs.size() * sizeof(RBX::JobRef))) return 0;
    for (auto ref = jobs.rbegin(); ref != jobs.rend(); ++ref) {
        RBX::Job job{};
        if (peek(target.Pid, ref->Job, &job, sizeof job) && std::string_view(job.Name, HEARTBEAT.size()) == HEARTBEAT) return ref->Job;
    }
    return 0;
}

static std::vector<Region> nvidiagifts(pid_t pid) {
    std::vector<Region> gifts;
    std::ifstream smaps("/proc/" + std::to_string(pid) + "/smaps");
    Region region;
    bool writable = false;
    for (std::string line; std::getline(smaps, line);) {
        Region next;
        char perms[5]{};
        size_t resident = 0;
        if (std::sscanf(line.c_str(), "%lx-%lx %4s", &next.Start, &next.End, perms) == 3) {
            region = next;
            writable = std::string_view(perms) == "rwxp" && line.contains("nvidia"); // they ship rwx pages in 2026 and nobody stopped them
        } else if (writable && std::sscanf(line.c_str(), "Rss: %zu", &resident) == 1 && resident * 1024 == region.End - region.Start) {
            gifts.push_back(region);
        }
    }
    return gifts;
}

static uintptr_t huntcave(pid_t pid, size_t size) {
    for (const Region& region : nvidiagifts(pid)) {
        std::vector<uint8_t> code(region.End - region.Start);
        if (!peek(pid, region.Start, code.data(), code.size())) continue;
        const auto padding = std::search_n(code.begin(), code.end(), size + 16, uint8_t{ 0xCC });
        if (padding != code.end()) return (region.Start + static_cast<uintptr_t>(padding - code.begin()) + 15) & ~uintptr_t{ 15 };
    }
    return 0;
}

static uintptr_t huntexport(pid_t pid, std::string_view library, std::string_view symbol) {
    std::ifstream maps("/proc/" + std::to_string(pid) + "/maps");
    for (std::string line; std::getline(maps, line);) {
        uintptr_t start = 0, offset = 0;
        if (!line.ends_with(library) || std::sscanf(line.c_str(), "%lx-%*x %*s %lx", &start, &offset) != 2 || offset) continue;
        std::ifstream file("/proc/" + std::to_string(pid) + "/root" + line.substr(line.find('/')), std::ios::binary);
        const std::string image{ std::istreambuf_iterator<char>(file), {} };
        const auto grab = [&image](size_t at, auto& out) { return at + sizeof out <= image.size() && std::memcpy(&out, image.data() + at, sizeof out); };
        Elf64_Ehdr header{};
        if (!grab(0, header)) return 0;
        for (size_t i = 0; i < header.e_shnum; ++i) {
            Elf64_Shdr table{}, names{};
            if (!grab(header.e_shoff + i * sizeof table, table) || table.sh_type != SHT_DYNSYM) continue;
            if (!grab(header.e_shoff + table.sh_link * sizeof names, names)) return 0;
            for (size_t at = table.sh_offset; at < table.sh_offset + table.sh_size; at += sizeof(Elf64_Sym)) {
                Elf64_Sym entry{};
                if (!grab(at, entry) || !entry.st_value || names.sh_offset + entry.st_name >= image.size()) continue;
                if (symbol == image.c_str() + names.sh_offset + entry.st_name) return start + entry.st_value;
            }
        }
        return 0;
    }
    return 0;
}

static bool ishooked(const Ride& ride) {
    uintptr_t vtable = 0;
    return peek(ride.Pid, ride.Job, &vtable, sizeof vtable) && vtable == ride.Fake;
}

static bool hijackstep(Ride& ride, uintptr_t low, uintptr_t high) {
    Payload payload{};
    std::memcpy(payload.Format, "%s", 3);
    if (!peek(ride.Pid, ride.Job, &ride.VTable, sizeof ride.VTable) || ride.VTable < low) return false;
    if (!peek(ride.Pid, ride.VTable - RTTI_SLOTS * sizeof(uintptr_t), payload.VTable.data(), sizeof payload.VTable)) return false;
    uintptr_t& step = payload.VTable[RTTI_SLOTS + STEP_SLOT];
    if (step < low || step >= high) return false;
    payload.Step = step;
    step = ride.Cave;

    const size_t stubsize = static_cast<size_t>(ridepayload - ridestub);
    std::vector<uint8_t> cave(ride.Size);
    std::memcpy(cave.data(), ridestub, stubsize);
    std::memcpy(cave.data() + stubsize, &payload, sizeof payload);
    ride.Mailbox = ride.Cave + stubsize;
    ride.Fake = ride.Mailbox + offsetof(Payload, VTable) + RTTI_SLOTS * sizeof(uintptr_t);
    return poke(ride.Pid, ride.Cave, cave.data(), cave.size()) && poke(ride.Pid, ride.Job, &ride.Fake, sizeof ride.Fake);
}

static std::optional<uint64_t> callgame(Ride& ride, uintptr_t function, const std::array<uint64_t, 6>& args) {
    if (ride.Stuck || !ishooked(ride)) return std::nullopt;
    Payload mail{};
    mail.Function = function;
    mail.Args = args;
    const uint32_t armed = 1;
    if (!poke(ride.Pid, ride.Mailbox + offsetof(Payload, Function), &mail.Function, offsetof(Payload, Format) - offsetof(Payload, Function))) return std::nullopt;
    if (!poke(ride.Pid, ride.Mailbox + offsetof(Payload, Armed), &armed, sizeof armed)) return std::nullopt;
    const auto deadline = std::chrono::steady_clock::now() + PATIENCE;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!peek(ride.Pid, ride.Mailbox + offsetof(Payload, Done), &mail.Done, sizeof mail.Done)) return std::nullopt;
        if (mail.Done && peek(ride.Pid, ride.Mailbox + offsetof(Payload, Result), &mail.Result, sizeof mail.Result)) return mail.Result;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ride.Stuck = true;
    return std::nullopt;
}

static void letgo(const Ride& ride) {
    if (ishooked(ride) && poke(ride.Pid, ride.Job, &ride.VTable, sizeof ride.VTable)) std::printf("[*] unhooked Heartbeat\n");
    else std::printf("[!] Heartbeat is gone\n");
    std::this_thread::sleep_for(COOLDOWN);
    const std::vector<uint8_t> padding(ride.Size, 0xCC);
    if (ride.Stuck || !poke(ride.Pid, ride.Cave, padding.data(), padding.size())) std::printf("[!] cave stays where it is\n");
}

static bool shout(Ride& ride, uintptr_t function, uintptr_t buffer, RBX::MessageType type, const std::string& text) {
    const std::string note = text.substr(0, TEXT_ROOM - 1);
    return poke(ride.Pid, buffer, note.c_str(), note.size() + 1) && callgame(ride, function, { type, ride.Mailbox + offsetof(Payload, Format), buffer });
}

static bool pressf9(Ride& ride, uintptr_t function) {
    const bool down = callgame(ride, function, { 0, 0, 1, KEY_F9 }).has_value();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    return callgame(ride, function, { 0, 0, 0, KEY_F9 }).has_value() && down;
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::ios::sync_with_stdio(false);
    struct sigaction quit{};
    quit.sa_handler = [](int) { g_enough = 1; };
    for (const int signal : { SIGINT, SIGTERM, SIGHUP }) sigaction(signal, &quit, nullptr);

    RBX::MessageType type = RBX::MessageInfo;
    std::string text = "linusware injected!";
    bool frames = false, console = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--output") type = RBX::MessageOutput;
        else if (arg == "--warn") type = RBX::MessageWarning;
        else if (arg == "--error") type = RBX::MessageError;
        else if (arg == "--frames") frames = true;
        else if (arg == "--f9") console = true;
        else text = arg;
    }

    const std::optional<Target> target = huntsober();
    if (!target) {
        std::printf("[!] sober isnt running\n");
        return 1;
    }
    const uintptr_t print = target->Base + RBX::StandardOut::printf;
    std::printf("[*] pid %d\n[*] base %#lx\n[*] RBX::StandardOut::printf %#lx\n", target->Pid, target->Base, print);

    std::array<uint8_t, PRINTF_HEAD.size()> head{};
    if (!peek(target->Pid, print, head.data(), head.size()) || head != PRINTF_HEAD) {
        std::printf("[!] thats not printf anymore\n");
        return 1;
    }
    const uintptr_t allocate = huntexport(target->Pid, "/libc.so.6", "malloc");
    const uintptr_t release = huntexport(target->Pid, "/libc.so.6", "free");
    if (!allocate || !release) {
        std::printf("[!] no malloc in libc wtf\n");
        return 1;
    }

    Ride ride;
    ride.Pid = target->Pid;
    ride.Job = huntheartbeat(*target);
    if (!ride.Job) {
        std::printf("[!] no Heartbeat join a game first\n");
        return 1;
    }
    std::printf("[*] Heartbeat %#lx\n", ride.Job);
    ride.Size = static_cast<size_t>(ridepayload - ridestub) + sizeof(Payload);
    ride.Cave = huntcave(ride.Pid, ride.Size);
    if (!ride.Cave) {
        std::printf("[!] no cave big enough\n");
        return 1;
    }
    std::printf("[*] cave %#lx\n", ride.Cave);
    if (!hijackstep(ride, target->Base, target->End)) {
        std::printf("[!] cant hook Heartbeat\n[!] %s\n", std::strerror(errno));
        return 1;
    }

    size_t printed = 0;
    const uintptr_t buffer = callgame(ride, allocate, { TEXT_ROOM }).value_or(0);
    if (buffer) {
        std::printf("[*] buffer %#lx\n", buffer);
        if (console && !pressf9(ride, target->Base + RBX::NativeGLInterface::nativePassKeyEvent)) std::printf("[!] f9 didnt go through\n");
        if (!frames) printed += shout(ride, print, buffer, type, text);
        else for (std::string frame; !g_enough && std::getline(std::cin, frame, '\f');) {
            if (frame.empty()) continue;
            if (!shout(ride, print, buffer, type, frame)) break;
            ++printed;
        }
        callgame(ride, release, { buffer });
    }
    if (ride.Stuck) std::printf("[!] the game never answered\n");
    letgo(ride);
    std::printf("[*] printed %zu\n", printed);
    return !printed;
}
