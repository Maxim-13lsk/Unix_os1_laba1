#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

constexpr size_t BUF_SIZE = 65536;

class Sha1 {
public:
    using Digest = std::array<uint8_t, 20>;

    Sha1() : state_{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0} {}

    void update(const uint8_t *data, size_t len)
    {
        total_bits_ += static_cast<uint64_t>(len) * 8;
        while (len > 0) {
            size_t take = std::min(len, block_.size() - block_len_);
            std::memcpy(block_.data() + block_len_, data, take);
            block_len_ += take;
            data += take;
            len -= take;
            if (block_len_ == block_.size()) {
                process_block(block_.data());
                block_len_ = 0;
            }
        }
    }

    Digest finish()
    {
        uint64_t bits = total_bits_;

        const uint8_t one = 0x80, zero = 0;
        update(&one, 1);
        while (block_len_ != 56)
            update(&zero, 1);

        uint8_t len_be[8];
        for (int i = 0; i < 8; i++)
            len_be[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
        update(len_be, 8);

        Digest out;
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 4; j++)
                out[4 * i + j] = static_cast<uint8_t>(state_[i] >> (24 - 8 * j));
        return out;
    }

private:
    static uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

    // Обработка одного полного 64-байтного блока.
    void process_block(const uint8_t *p)
    {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {  // первые 16 слов - сами данные (big-endian)
            w[i] = (uint32_t(p[4 * i]) << 24) | (uint32_t(p[4 * i + 1]) << 16) |
                   (uint32_t(p[4 * i + 2]) << 8) | uint32_t(p[4 * i + 3]);
        }
        for (int i = 16; i < 80; i++)
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

        uint32_t a = state_[0], b = state_[1], c = state_[2];
        uint32_t d = state_[3], e = state_[4];

        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else             { f = b ^ c ^ d;                   k = 0xCA62C1D6; }

            uint32_t tmp = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = tmp;
        }

        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
    }

    std::array<uint32_t, 5> state_;
    uint64_t total_bits_ = 0;
    std::array<uint8_t, 64> block_{};
    size_t block_len_ = 0;
};

static std::optional<Sha1::Digest> hash_file(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;

    std::vector<char> buf(BUF_SIZE);
    Sha1 sha;
    while (in) {
        in.read(buf.data(), buf.size());
        sha.update(reinterpret_cast<const uint8_t *>(buf.data()),
                   static_cast<size_t>(in.gcount()));
    }
    if (in.bad())  // eof - это нормально, bad - настоящая ошибка
        return std::nullopt;

    return sha.finish();
}

struct FileEntry {
    std::string path;
    dev_t dev;               // на какой файловой системе лежит файл
    ino_t ino;               // номер inode: у жёстких ссылок он одинаковый
    off_t size;
    nlink_t nlink;           // сколько имён сейчас у этого inode
    Sha1::Digest hash;
};

static void add_file(const std::string &path, std::vector<FileEntry> &files)
{

    struct stat sb;
    if (lstat(path.c_str(), &sb) != 0) {
        std::cerr << "Не удалось получить информацию: " << path << ": "
                  << std::strerror(errno) << "\n";
        return;
    }
    if (!S_ISREG(sb.st_mode))
        return;

    auto hash = hash_file(path);
    if (!hash) {
        std::cerr << "Не удалось прочитать " << path << ": "
                  << std::strerror(errno) << "\n";
        return;
    }

    files.push_back({path, sb.st_dev, sb.st_ino, sb.st_size, sb.st_nlink, *hash});
}

static bool collect_files(const std::string &dir, std::vector<FileEntry> &files)
{
    std::error_code ec;
    fs::recursive_directory_iterator it(
        dir, fs::directory_options::skip_permission_denied, ec);
    const fs::recursive_directory_iterator end;
    if (ec) {
        std::cerr << "Не удалось открыть каталог " << dir << ": " << ec.message() << "\n";
        return false;
    }

    while (it != end) {
        add_file(it->path().string(), files);
        it.increment(ec);
        if (ec) {
            std::cerr << "Обход прерван: " << ec.message() << "\n";
            return false;
        }
    }
    return true;
}

static int files_equal(const std::string &p1, const std::string &p2)
{
    std::ifstream f1(p1, std::ios::binary), f2(p2, std::ios::binary);
    if (!f1 || !f2)
        return -1;

    std::vector<char> b1(BUF_SIZE), b2(BUF_SIZE);
    for (;;) {
        f1.read(b1.data(), b1.size());
        f2.read(b2.data(), b2.size());
        std::streamsize n1 = f1.gcount(), n2 = f2.gcount();
        if (f1.bad() || f2.bad())
            return -1;
        if (n1 != n2 || std::memcmp(b1.data(), b2.data(), static_cast<size_t>(n1)) != 0)
            return 0;
        if (n1 == 0)
            return 1;  // оба файла закончились одновременно
    }
}

static bool replace_with_link(const std::string &original, const std::string &duplicate)
{
    const std::string tmp = duplicate + ".dedup." + std::to_string(getpid()) + ".tmp";

    // link() - системный вызов, создающий второе имя для того же inode
    // (fs::create_hard_link - просто обёртка над ним).
    if (link(original.c_str(), tmp.c_str()) != 0)
        return false;

    if (rename(tmp.c_str(), duplicate.c_str()) != 0) {
        int saved = errno;
        unlink(tmp.c_str());
        errno = saved;
        return false;
    }
    return true;
}

int main(int argc, char *argv[])
{
    bool dry_run = false, bad_args = false;
    std::string dir;

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "-n")
            dry_run = true;
        else if (dir.empty())
            dir = arg;
        else
            bad_args = true;
    }
    if (dir.empty() || bad_args) {
        std::cerr << "Использование: " << argv[0] << " [-n] <каталог>\n";
        return 1;
    }

    struct stat st;
    if (stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        std::cerr << dir << " не является каталогом\n";
        return 1;
    }

    std::vector<FileEntry> files;
    if (!collect_files(dir, files))
        return 1;
    std::cout << "Найдено файлов: " << files.size() << "\n";

    using Key = std::pair<dev_t, Sha1::Digest>;
    std::map<Key, std::vector<const FileEntry *>> groups;
    for (const FileEntry &f : files)
        groups[{f.dev, f.hash}].push_back(&f);

    size_t replaced = 0, already = 0, errors = 0;
    unsigned long long freed = 0;

    for (auto &entry : groups) {
        std::vector<const FileEntry *> &group = entry.second;
        if (group.size() < 2)
            continue;

        std::sort(group.begin(), group.end(),
                  [](const FileEntry *a, const FileEntry *b) { return a->path < b->path; });

        const FileEntry *orig = group.front();

        for (size_t k = 1; k < group.size(); k++) {
            const FileEntry *dup = group[k];

            if (dup->ino == orig->ino) {
                already++;
                continue;
            }

            int eq = files_equal(orig->path, dup->path);
            if (eq != 1) {
                std::cerr << "Пропуск " << dup->path << ": "
                          << (eq == 0 ? "содержимое отличается (коллизия хэша)"
                                      : "ошибка чтения")
                          << "\n";
                errors++;
                continue;
            }

            if (dry_run) {
                std::cout << "[-n] " << dup->path << " -> " << orig->path << "\n";
                replaced++;
                continue;
            }

            if (!replace_with_link(orig->path, dup->path)) {
                std::cerr << "Не удалось заменить " << dup->path << ": "
                          << std::strerror(errno) << "\n";
                errors++;
                continue;
            }

            std::cout << "Заменён: " << dup->path << " -> " << orig->path << "\n";
            replaced++;
            if (dup->nlink == 1)
                freed += static_cast<unsigned long long>(dup->size);
        }
    }

    std::cout << "\nЗаменено на жёсткие ссылки: " << replaced << "\n";
    std::cout << "Уже были ссылками на один файл: " << already << "\n";
    if (!dry_run)
        std::cout << "Освобождено не менее: " << freed << " байт\n";
    if (errors)
        std::cout << "Ошибок: " << errors << "\n";

    return errors ? 2 : 0;
}
