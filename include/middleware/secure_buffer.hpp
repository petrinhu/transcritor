#pragma once

#include <vector>
#include <algorithm>
#include <iterator>
#include <cstring>
#include <limits>
#include <new>
#include <openssl/crypto.h>

// ID-231: ZeroingAllocator e SecureVec migraram para a Foundation (secure_memory.hpp),
// pois a porta ICriptografia (Foundation) expõe SecureString — o tipo do segredo é
// parte do contrato de segurança e pertence à camada das portas. Este header passa a
// reusar a MESMA política de wipe (uma única definição), evitando duplicação.
#include "foundation/secure_memory.hpp"

/**
 * @class SecureBuffer
 * @brief Buffer de áudio que limpa a memória ao ser destruído.
 *
 * Camada: Middleware
 * Responsabilidade: Garantir que dados sensíveis de áudio (LGPD)
 * sejam removidos da RAM após o uso.
 *
 * ID-233: o crescimento via redimensionar() zera o bloco antigo ANTES do
 * realloc do std::vector, fechando a janela em que uma cópia do PCM ficaria
 * órfã no heap.
 *
 * ID-275: o crescimento por acúmulo (antes feito via `vector().insert(...)`, que
 * escapava do controle do SecureBuffer e liberava o bloco antigo sem cleanse)
 * passou a usar anexar(), que roteia o realloc por redimensionar(). O acessor
 * vector() mutável permanece para leitura e mutação IN-PLACE (sem mudar o
 * tamanho); crescer por ele é o risco residual documentado naquele método.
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

    /**
     * @brief Redimensiona zerando o bloco antigo se houver realloc (ID-233).
     *
     * Um `data_.resize(size)` direto, quando `size` excede a capacidade atual,
     * faz o std::vector alocar um bloco novo, COPIAR o conteúdo sensível para
     * lá e LIBERAR o bloco antigo sem zerá-lo — deixando uma cópia decifrável
     * do PCM órfã no heap. Aqui detectamos o caso de realloc e, em vez de
     * delegar cegamente: copiamos o conteúdo vivo para um SecureVec que se
     * autozera, zeramos via OPENSSL_cleanse a CAPACIDADE inteira do bloco antigo
     * e só então reconstruímos data_ (cujo assign libera o bloco antigo já
     * cleansed).
     *
     * Caminhos:
     *  - size <= capacity():        resize in-place, sem realloc → seguro (encolher zera a cauda).
     *  - size  > capacity():        realloc controlado com cleanse do bloco antigo.
     *
     * Nota (ID-233/ID-275): isto cobre o crescimento feito ATRAVÉS do
     * SecureBuffer (redimensionar() e anexar(), que delega a redimensionar()).
     * Crescer por `vector().insert(...)`/push_back direto NÃO passa por aqui e
     * liberaria o bloco antigo sem cleanse — por isso o acúmulo do pipeline usa
     * anexar(); ver o aviso no acessor vector().
     */
    void redimensionar(size_t size) {
        if (size > data_.capacity()) {
            // Realloc inevitável. Um data_.resize() direto copiaria o conteúdo
            // sensível para um bloco novo e liberaria o antigo SEM zerá-lo.
            // Aqui materializamos o destino num vetor que se autozera (SecureVec
            // → ZeroingAllocator) — assim, mesmo se uma realocação intermediária
            // ou exceção ocorrer, nenhum bloco com PCM escapa sem cleanse.
            SecureVec<T> destinoSeguro;
            destinoSeguro.reserve(size);
            destinoSeguro.assign(data_.begin(), data_.end()); // copia o vivo
            destinoSeguro.resize(size);                        // zera a cauda nova

            // Zera fisicamente o bloco antigo de data_ ANTES de substituí-lo.
            // Cobre a CAPACIDADE inteira (não só size()): a região ociosa
            // [size, capacity) do bloco antigo pode reter PCM de escritas
            // anteriores e seria liberada sem wipe pelo assign abaixo.
            if (data_.data() != nullptr && data_.capacity() != 0) {
                OPENSSL_cleanse(data_.data(), data_.capacity() * sizeof(T));
            }
            // Reconstrói data_ a partir do destino seguro. Como size > capacity
            // antiga, o assign realoca data_ (bloco novo) e libera o antigo —
            // já zerado acima. A cópia viva reside no bloco novo de data_; o
            // destinoSeguro é destruído ao sair de escopo e seu bloco é zerado
            // pelo ZeroingAllocator (fail-secure inclusive em exceção).
            data_.assign(destinoSeguro.begin(), destinoSeguro.end());
        } else {
            // Sem realloc: resize in-place. Se ENCOLHER, zere a cauda que sai do
            // tamanho lógico mas permanece dentro da capacidade — essa região
            // não é liberada, então o dtor/limpar (que usa size()) não a
            // alcançaria, deixando PCM residual vivo na capacidade ociosa.
            const size_t antigo = data_.size();
            if (size < antigo) {
                OPENSSL_cleanse(data_.data() + size, (antigo - size) * sizeof(T));
            }
            data_.resize(size);
        }
    }

    [[nodiscard]] size_t tamanho() const { return data_.size(); }
    [[nodiscard]] T* data() { return data_.data(); }
    [[nodiscard]] const T* data() const { return data_.data(); }

    /**
     * @brief Anexa amostras ao fim do buffer SEM deixar PCM órfão no heap (ID-275).
     *
     * O `vector().insert(...)` direto cresceria o std::vector interno realocando
     * fora do controle do SecureBuffer — o bloco antigo com PCM sensível seria
     * liberado pelo std::vector SEM OPENSSL_cleanse. Aqui o crescimento é roteado
     * por redimensionar(), que detecta o realloc, zera o bloco antigo (cobrindo
     * toda a capacidade) e só então copia os dados vivos para o bloco novo.
     *
     * Caminho sem realloc (size+n <= capacity): redimensionar faz resize in-place
     * e a cópia abaixo escreve direto na cauda — zero blocos órfãos.
     */
    template <typename It>
    void anexar(It primeiro, It ultimo) {
        const size_t antigo = data_.size();
        const auto n = static_cast<size_t>(std::distance(primeiro, ultimo));
        if (n == 0) return;
        redimensionar(antigo + n);                 // cresce seguro (cleanse do bloco antigo)
        std::copy(primeiro, ultimo, data_.begin() + static_cast<ptrdiff_t>(antigo));
    }

    /**
     * @brief Acesso ao buffer subjacente como vetor mutável.
     *
     * @warning ID-275 — risco residual: escritas in-place (índice/iterador) são
     * seguras, mas QUALQUER operação de crescimento por aqui (`insert`, `push_back`,
     * `resize` aumentando, `reserve`) realoca o std::vector POR FORA do SecureBuffer
     * e libera o bloco antigo SEM OPENSSL_cleanse, deixando PCM decifrável órfão no
     * heap. Para crescer use `anexar()` / `redimensionar()`; este acessor é só para
     * leitura e mutação in-place sem mudar o tamanho.
     */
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

