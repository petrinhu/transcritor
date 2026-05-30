#pragma once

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

    /**
     * @brief Adota um vector existente por move, colocando-o sob proteção RAII.
     *
     * ID-176: permite mover dados sensíveis já materializados (ex.: PCM de voz
     * acumulado) para dentro do SecureBuffer SEM cópia intermediária. O bloco de
     * heap adotado será zerado por OPENSSL_cleanse no destrutor — inclusive quando
     * o escopo for desfeito por exceção. O std::move transfere o ponteiro de heap
     * (não copia), então a origem não retém o bloco após a construção.
     */
    explicit SecureBuffer(std::vector<T>&& origem) noexcept : data_(std::move(origem)) {}

    ~SecureBuffer() {
        limpar();
    }

    // Proibir cópia para evitar duplicatas na RAM
    SecureBuffer(const SecureBuffer&) = delete;
    SecureBuffer& operator=(const SecureBuffer&) = delete;

    // Permitir move (swap-then-clear: garante zeroização do buffer antigo do
    // destino via RAII antes da liberação — LGPD/PII).
    SecureBuffer(SecureBuffer&& other) noexcept {
        // `data_` começa vazio; swap equivale ao move e deixa `other` vazia.
        data_.swap(other.data_);
    }
    SecureBuffer& operator=(SecureBuffer&& other) noexcept {
        if (this != &other) {
            // Troca: o buffer antigo do destino passa para `other`...
            data_.swap(other.data_);
            // ...e é zerado fisicamente (OPENSSL_cleanse) e liberado, deixando
            // a origem com tamanho 0 (semântica de move simétrica ao ctor).
            other.zerarELiberar();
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
            // OPENSSL_cleanse impede dead-store elimination pelo compilador.
            // Preserva o tamanho/capacidade do buffer (apenas zera o conteúdo).
            OPENSSL_cleanse(data_.data(), data_.size() * sizeof(T));
        }
    }

private:
    // Zera fisicamente o conteúdo e libera a memória, deixando o buffer vazio
    // (tamanho 0). Distinto de limpar() (que preserva o tamanho). Usado no
    // move-assign sobre a origem para esvaziá-la após a zeroização — garante
    // que dados sensíveis nunca sobrevivem em RAM nem como bytes nem como slot.
    void zerarELiberar() noexcept {
        limpar();
        std::vector<T>().swap(data_);  // troca por vazio: libera e zera o size
    }

    std::vector<T> data_;
};

