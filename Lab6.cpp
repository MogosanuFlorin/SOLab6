#define _CRT_SECURE_NO_WARNINGS // Adaugat preventiv, desi strcpy_s rezolva problema
#include <iostream>
#include <string>
#include <random>
#include <thread>
#include <chrono>
#include <cstring>

// Platform specific headers
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <semaphore.h>
#include <unistd.h>
#include <sys/wait.h>
#endif

// ... RESTUL CLASELOR (SharedMemory, CrossPlatformSemaphore) RAMAN NESCHIMBATE ...
// ... (Copiaza clasele din raspunsul anterior aici daca nu le mai ai) ...

// (Pentru claritate, includ doar main-ul modificat mai jos)

// --- Configuration ---
const char* SHM_NAME = "/my_counter_shm_v3";
const char* SEM_NAME = "/my_counter_sem_v3";
const int TARGET_NUMBER = 1000;

struct SharedData { int counter; };

class CrossPlatformSemaphore {
    // ... (Codul clasei CrossPlatformSemaphore ramane la fel) ...
    // Daca ai nevoie de el complet, spune-mi.
private:
#ifdef _WIN32
    HANDLE sem_handle;
#else
    sem_t* sem_handle;
#endif
public:
    CrossPlatformSemaphore() {
#ifdef _WIN32
        sem_handle = CreateSemaphoreA(NULL, 1, 1, SEM_NAME);
        if (sem_handle == NULL) exit(1);
#else
        sem_handle = sem_open(SEM_NAME, O_CREAT, 0644, 1);
        if (sem_handle == SEM_FAILED) exit(1);
#endif
    }
    ~CrossPlatformSemaphore() {
#ifdef _WIN32
        CloseHandle(sem_handle);
#else
        sem_close(sem_handle);
#endif
    }
    void acquire() {
#ifdef _WIN32
        WaitForSingleObject(sem_handle, INFINITE);
#else
        sem_wait(sem_handle);
#endif
    }
    void release() {
#ifdef _WIN32
        ReleaseSemaphore(sem_handle, 1, NULL);
#else
        sem_post(sem_handle);
#endif
    }
};

class SharedMemory {
    // ... (Codul clasei SharedMemory ramane la fel) ...
private:
    SharedData* data_ptr;
#ifdef _WIN32
    HANDLE map_file;
#else
    int shm_fd;
#endif
    bool is_creator;
public:
    SharedMemory() : data_ptr(nullptr), is_creator(false) {
#ifdef _WIN32
        map_file = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SharedData), SHM_NAME);
        if (GetLastError() != ERROR_ALREADY_EXISTS) is_creator = true;
        data_ptr = (SharedData*)MapViewOfFile(map_file, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedData));
#else
        shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
        struct stat mapstat;
        if (fstat(shm_fd, &mapstat) != -1 && mapstat.st_size == 0) {
            ftruncate(shm_fd, sizeof(SharedData));
            is_creator = true;
        }
        data_ptr = (SharedData*)mmap(0, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
#endif
        if (is_creator) {
            data_ptr->counter = 0;
            std::cout << "[System] Memory initialized to 0." << std::endl;
        }
    }
    ~SharedMemory() {
#ifdef _WIN32
        UnmapViewOfFile(data_ptr);
        CloseHandle(map_file);
#else
        munmap(data_ptr, sizeof(SharedData));
        close(shm_fd);
#endif
    }
    SharedData* get() { return data_ptr; }
};

void run_process_logic(std::string name) {
    SharedMemory shm;
    CrossPlatformSemaphore sem;
    SharedData* data = shm.get();
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> coin_toss(1, 2);

    while (true) {
        sem.acquire();
        if (data->counter >= TARGET_NUMBER) {
            sem.release();
            break;
        }
        while (true) {
            if (data->counter >= TARGET_NUMBER) break;
            int roll = coin_toss(gen);
            if (roll == 2) {
                data->counter++;
                std::cout << "[" << name << "] Coin 2 -> Count: " << data->counter << std::endl;
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            else {
                std::cout << "[" << name << "] Coin 1 -> Yielding." << std::endl;
                break;
            }
        }
        sem.release();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // --- WINDOWS IMPLEMENTATION ---
    if (argc > 1 && std::string(argv[1]) == "child_worker") {
        run_process_logic("Process 2 (Child)");
        return 0;
    }

    std::cout << "[Launcher] Starting Process 1 and spawning Process 2..." << std::endl;

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    std::string cmdLine = std::string(argv[0]) + " child_worker";
    char cmdLineMutable[1024];

    // *** FIXUL ESTE AICI: Folosim strcpy_s ***
    strcpy_s(cmdLineMutable, sizeof(cmdLineMutable), cmdLine.c_str());

    if (!CreateProcessA(NULL, cmdLineMutable, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        std::cerr << "Failed to create child process." << std::endl;
        return 1;
    }

    run_process_logic("Process 1 (Parent)");

    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

#else
    // --- LINUX IMPLEMENTATION ---
    pid_t pid = fork();
    if (pid == -1) {
        return 1;
    }
    else if (pid == 0) {
        run_process_logic("Process 2 (Child)");
        return 0;
    }
    else {
        std::cout << "[Launcher] Forked child with PID " << pid << std::endl;
        run_process_logic("Process 1 (Parent)");
        wait(NULL);
    }
#endif

    std::cout << "[System] Both processes finished." << std::endl;
    // Adaugat pentru a nu se inchide consola imediat pe Windows
    std::cin.ignore();
    return 0;
}