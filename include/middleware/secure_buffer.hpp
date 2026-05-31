#pragma once

#include <vector>
#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <openssl/crypto.h>

/**
 * @struct ZeroingAllocator
 * @brief Allocator que zera fisicamente (OPENSSL_cleanse) o bloco antes de liberá-lo.
 *
 * Camada: Middleware
 *
 * ID-233: um `std::vector` comum realoca em resize()/insert()/push_back()/
 * reserve() quando a capacidade é excedida — aloca um bloco NOVO, copia os
 * dados sensíveis para lá e libera o bloco ANTIGO. Um OPENSSL_cleanse acoplado
 * ao destrutor só alcança o bloco *atual*; o bloco antigo é liberado por
 * `std::allocator::deallocate` SEM zeroização, deixando uma cópia decifrável do
 * PCM de voz (dado biométrico) órfã no heap até ser sobrescrita por outra
 * alocação qualquer.
 *
 * Movendo a zeroização para o `deallocate()` do allocator, TODA liberação de
 * memória do vector — cada realloc intermediário E a liberação final no dtor —
 * passa obrigatoriamente pelo cleanse. É fail-secure por construção: nenhum
 * caminho de liberação do std::vector escapa do wipe, inclusive os que o autor
 * do código não previu (push_back/insert/reserve/assign/shrink_to_fit).
 *
 * Padrão consagrado (análogo a OPENSSL_secure_allocator e boost::secure_allocator).
 * Deriva de std::allocator<T> reusando allocate() (zero overhead na alocação) e
 * sobrescreve apenas deallocate().
 *
 * ── Por que NÃO é (ainda) o allocator do SecureBuffer::data_ (ID-233) ──
 * Trocar `data_` para `std::vector<T, ZeroingAllocator<T>>` muda o tipo de
 * retorno de `vector()`, que deixa de converter para os consumidores de
 * interface da Foundation/Middleware que recebem `std::vector<float>&`
 * (SupressorRuido::processar, ProcessadorVAD::detectarVoz e congêneres). Essa
 * propagação atravessa contratos de interface e é uma decisão arquitetural
 * (sugestão de follow-up: assinaturas em `std::span<float>`/`std::span<const
 * float>`, que aceitam buffer contíguo de qualquer allocator sem acoplar a
 * interface ao container). Enquanto isso, o ZeroingAllocator fica disponível
 * como tipo testável e reutilizável (ex.: `SecureVec<T>` abaixo), e o caminho
 * de crescimento *controlado* pelo SecureBuffer é coberto por redimensionar().
 */
template <typename T>
struct ZeroingAllocator : std::allocator<T> {
    using value_type = T;

    // Rebind: contêineres da STL podem precisar alocar tipos auxiliares (nós,
    // etc.) a partir deste allocator; o rebind preserva a política de zeroização.
    template <typename U>
    struct rebind { using other = ZeroingAllocator<U>; };

    ZeroingAllocator() noexcept = default;

    // Conversão entre rebinds (exigida pelo Allocator requirements da STL).
    template <typename U>
    ZeroingAllocator(const ZeroingAllocator<U>&) noexcept {}

    /**
     * @brief Libera o bloco, zerando-o fisicamente antes via OPENSSL_cleanse.
     *
     * `n` é a contagem de elementos T (contrato da STL); o tamanho em bytes é
     * `n * sizeof(T)`. OPENSSL_cleanse impede que o compilador elimine o store
     * "morto" (dead-store elimination) — diferente de memset, que o otimizador
     * pode remover por o bloco estar prestes a ser liberado.
     */
    void deallocate(T* ptr, std::size_t n) noexcept {
        if (ptr != nullptr && n != 0) {
            OPENSSL_cleanse(ptr, n * sizeof(T));
        }
        std::allocator<T>::deallocate(ptr, n);
    }
};

// Dois ZeroingAllocator são sempre intercambiáveis (stateless) — exigência do
// Allocator requirements para que swap/move de containers funcione.
template <typename T, typename U>
constexpr bool operator==(const ZeroingAllocator<T>&, const ZeroingAllocator<U>&) noexcept { return true; }
template <typename T, typename U>
constexpr bool operator!=(const ZeroingAllocator<T>&, const ZeroingAllocator<U>&) noexcept { return false; }

/**
 * @brief Vector cujo armazenamento é zerado a cada realloc e na liberação.
 *
 * Apelido pronto para uso onde NÃO há a restrição de assinatura de interface
 * que impede o SecureBuffer de adotá-lo internamente (ID-233). Qualquer
 * crescimento (push_back/insert/resize/reserve) que realoque zera o bloco
 * antigo automaticamente.
 */
template <typename T>
using SecureVec = std::vector<T, ZeroingAllocator<T>>;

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
 * órfã no heap. Para o caminho de crescimento por `vector().insert(...)` (que
 * escapa do controle do SecureBuffer) ver a nota em ZeroingAllocator: a adoção
 * do allocator no `data_` depende de migrar as assinaturas dos consumidores
 * para `std::span` (follow-up arquitetural).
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
     * Nota (ID-233): isto cobre o crescimento feito ATRAVÉS do SecureBuffer.
     * Crescimento por `vector().insert(...)` direto realoca dentro do
     * std::vector e NÃO passa por aqui — só o allocator (ver ZeroingAllocator)
     * cobriria esse caso; ver nota de follow-up arquitetural.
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

