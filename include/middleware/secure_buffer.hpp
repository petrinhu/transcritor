#ifndef SECURE_BUFFER_HPP
#define SECURE_BUFFER_HPP

#include <vector>
#include <algorithm>
#include <cstring>
#include <openssl/crypto.h>

/**
 * @class SecureBuffer
 * @brief Buffer de áudio que limpa a memória ao ser destruído.
 * 
 * Camada: Middleware
 * Responsabilidade: Garantir que dados sensíveis de áudio (LGPD)
 * sejam removidos da RAM após o uso.
 */
template <typename T>
class SecureBuffer {
public:
    SecureBuffer() = default;
    explicit SecureBuffer(size_t size) : data_(size) {}
    
    ~SecureBuffer() {
        limpar();
    }

    // Proibir cópia para evitar duplicatas na RAM
    SecureBuffer(const SecureBuffer&) = delete;
    SecureBuffer& operator=(const SecureBuffer&) = delete;

    // Permitir move
    SecureBuffer(SecureBuffer&& other) noexcept : data_(std::move(other.data_)) {}
    SecureBuffer& operator=(SecureBuffer&& other) noexcept {
        if (this != &other) {
            limpar();
            data_ = std::move(other.data_);
        }
        return *this;
    }

    void redimensionar(size_t size) {
        data_.resize(size);
    }

    [[nodiscard]] size_t tamanho() const { return data_.size(); }
    [[nodiscard]] T* data() { return data_.data(); }
    [[nodiscard]] const T* data() const { return data_.data(); }
    
    std::vector<T>& vector() { return data_; }
    const std::vector<T>& vector() const { return data_; }

    void limpar() {
        if (!data_.empty()) {
            // OPENSSL_cleanse impede dead-store elimination pelo compilador
            OPENSSL_cleanse(data_.data(), data_.size() * sizeof(T));
        }
    }

private:
    std::vector<T> data_;
};

#endif // SECURE_BUFFER_HPP
