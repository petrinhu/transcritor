#pragma once

#include <memory>
#include <openssl/crypto.h>
#include <string>
#include <vector>

/**
 * @file secure_memory.hpp
 * @brief Primitivas de memória auto-zerável (ZeroingAllocator + SecureString/SecureVec).
 *
 * Camada: Foundation (primitiva de segurança transversal)
 *
 * ID-231: o material de segredo (chave-mestra, KEK/DEK em base64, plaintext médico
 * decifrado) precisa de zeroização garantida em TODA liberação de heap — inclusive os
 * reallocs intermediários que um container faz ao crescer (push_back/insert/reserve/
 * append/operator+=), que um OPENSSL_cleanse acoplado ao destrutor NÃO alcança (o
 * bloco antigo é liberado sem wipe e fica órfão no heap até ser sobrescrito).
 *
 * Movendo a zeroização para o `deallocate()` do allocator, qualquer container que use
 * ZeroingAllocator se torna fail-secure por construção: nenhum caminho de liberação
 * escapa do cleanse. SecureString e SecureVec aplicam essa política a std::string e
 * std::vector. Padrão consagrado (análogo a OPENSSL_secure_allocator e
 * boost::secure_allocator).
 *
 * ── Por que isto vive na Foundation (e não no Middleware) ──
 * A porta ICriptografia (Foundation) expõe SecureString na assinatura (setChaveMestre /
 * descriptografarTexto). O tipo do segredo é parte do contrato de segurança, logo
 * pertence à camada das portas. O Middleware (secure_buffer.hpp) passa a INCLUIR este
 * header e reusar o mesmo ZeroingAllocator — uma única definição da política de wipe.
 */

/**
 * @struct ZeroingAllocator
 * @brief Allocator que zera fisicamente (OPENSSL_cleanse) o bloco antes de liberá-lo.
 *
 * ID-233/ID-231: um container comum realoca em resize()/insert()/push_back()/reserve()/
 * append() quando a capacidade é excedida — aloca um bloco NOVO, copia os dados sensíveis
 * para lá e libera o bloco ANTIGO. Um OPENSSL_cleanse acoplado ao destrutor só alcança o
 * bloco *atual*; o bloco antigo é liberado por `std::allocator::deallocate` SEM zeroização,
 * deixando uma cópia decifrável do segredo (chave / PII de voz / plaintext médico) órfã no
 * heap até ser sobrescrita por outra alocação qualquer.
 *
 * Movendo a zeroização para o `deallocate()` do allocator, TODA liberação de memória do
 * container — cada realloc intermediário E a liberação final no dtor — passa
 * obrigatoriamente pelo cleanse. É fail-secure por construção: nenhum caminho de liberação
 * escapa do wipe, inclusive os que o autor do código não previu.
 *
 * Deriva de std::allocator<T> reusando allocate() (zero overhead na alocação) e
 * sobrescreve apenas deallocate().
 */
template <typename T> struct ZeroingAllocator : std::allocator<T> {
    using value_type = T;

    // Rebind: contêineres da STL podem precisar alocar tipos auxiliares (nós,
    // etc.) a partir deste allocator; o rebind preserva a política de zeroização.
    template <typename U> struct rebind {
        using other = ZeroingAllocator<U>;
    };

    ZeroingAllocator() noexcept = default;

    // Conversão entre rebinds (exigida pelo Allocator requirements da STL).
    template <typename U> ZeroingAllocator(const ZeroingAllocator<U>&) noexcept {}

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
constexpr bool operator==(const ZeroingAllocator<T>&, const ZeroingAllocator<U>&) noexcept {
    return true;
}
template <typename T, typename U>
constexpr bool operator!=(const ZeroingAllocator<T>&, const ZeroingAllocator<U>&) noexcept {
    return false;
}

/**
 * @brief Vector cujo armazenamento é zerado a cada realloc e na liberação.
 *
 * Qualquer crescimento (push_back/insert/resize/reserve) que realoque zera o bloco
 * antigo automaticamente. Apelido pronto para uso onde NÃO há restrição de assinatura
 * de interface que impeça sua adoção direta.
 */
template <typename T> using SecureVec = std::vector<T, ZeroingAllocator<T>>;

/**
 * @brief String de segredo que zera o buffer subjacente em toda liberação de heap.
 *
 * ID-231 (Opção C): material de segredo textual — chave-mestra, KEK/DEK em base64,
 * plaintext médico decifrado — carregado como SecureString para que NENHUMA cópia
 * sobreviva em RAM. Cada operação que realoca (operator+=, append, reserve, SSO→heap)
 * zera o bloco antigo via ZeroingAllocator; o destrutor zera o bloco final. Substitui o
 * padrão frágil "QString/std::string + OPENSSL_cleanse manual no fim", que perdia os
 * blocos intermediários de realloc e exigia o autor lembrar de cada caminho de saída.
 *
 * Nota (SSO): strings curtas podem residir no buffer interno do objeto (Small String
 * Optimization), não no heap — nesse caso o ZeroingAllocator não é acionado, mas o
 * objeto é destruído junto com seu escopo (stack/membro) e não deixa cópia órfã no heap.
 * O ganho é exatamente na transição para heap (segredos grandes) e nos reallocs.
 */
using SecureString = std::basic_string<char, std::char_traits<char>, ZeroingAllocator<char>>;
