#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

using Key256 = std::array<uint8_t, 32>;

bool RandomBytes(void* out, size_t size);
bool HmacSha256(const void* key, size_t keySize, const void* data, size_t dataSize, Key256& out);

// 8 символов из алфавита в 32 знака = 40 бит случайности. Перебор сдерживает медленный DeriveMasterKey.
std::wstring GeneratePairingCode();
// Пустая строка, если код введён неверно.
std::string NormalizePairingCode(const std::wstring& code);
// Нарочно медленная, доли секунды.
bool DeriveMasterKey(const std::string& normalizedCode, Key256& out);
// Пароль точки доступа. Код связи по нему можно найти только перебором через DeriveMasterKey. Пустая строка при ошибке.
std::wstring DeriveWifiPassword(const Key256& master);

// AES-256-GCM в одну сторону. Nonce - счётчик, поэтому ключ обязан быть новым в каждой сессии.
class CipherStream
{
public:
    static constexpr size_t TagSize = 16;

    CipherStream() = default;
    ~CipherStream();
    CipherStream(const CipherStream&) = delete;
    CipherStream& operator=(const CipherStream&) = delete;

    bool Init(const Key256& key);
    bool Seal(const uint8_t* plain, size_t size, uint8_t* outCipherAndTag);
    bool Open(const uint8_t* cipherAndTag, size_t plainSize, uint8_t* outPlain);

private:
    void* m_alg = nullptr;
    void* m_key = nullptr;
    uint64_t m_counter = 0;
};
