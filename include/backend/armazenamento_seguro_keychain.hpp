#pragma once

#include "foundation/IArmazenamentoSeguro.hpp"
#include <QString>
#include <expected>
#include <optional>

/**
 * @class ArmazenamentoSeguroKeychain
 * @brief Adapter de IArmazenamentoSeguro sobre QtKeychain (ID-169, ADR-0002).
 *
 * Camada: Backend (adapter do port Foundation IArmazenamentoSeguro).
 *
 * QtKeychain abstrai o keyring do SO: no Linux escolhe automaticamente entre
 * Secret Service (org.freedesktop.secrets / ksecretd) e KWallet (kwalletd6),
 * destrancado pela sessão de login. Substitui a guarda da chave-mestra em
 * QSettings texto-claro (vulnerabilidade que neutralizava toda a cripto AES-GCM).
 *
 * service = "voice-medical-transcriber" — namespace de chaves no keyring.
 *
 * ── Síncrono sobre API assíncrona ─────────────────────────────────────────────
 * QtKeychain é assíncrono (jobs QObject + sinal finished()). Este adapter expõe
 * a interface SÍNCRONA do port rodando um QEventLoop local até o job concluir.
 * Pressuposto de uso (ADR-0001 §4): chamado no boot, na main thread, sem sinais
 * concorrentes relevantes. NÃO usar de threads de worker (QtConcurrent) — abrir
 * event loop aninhado fora da thread dona do objeto seria race.
 *
 * ── Fail-secure (CONTRACT.md / IArmazenamentoSeguro) ──────────────────────────
 * EntryNotFound em recuperar() = std::optional vazio COM sucesso (primeiro boot).
 * Qualquer outro erro = std::unexpected tipado — NUNCA tratado como "vazio".
 * Confundir indisponível/bloqueado com inexistente faria o resolver gerar
 * chave-mestra nova → KEK diferente → banco existente PERMANENTEMENTE ilegível.
 */
class ArmazenamentoSeguroKeychain : public IArmazenamentoSeguro {
public:
    ArmazenamentoSeguroKeychain() = default;
    ~ArmazenamentoSeguroKeychain() override = default;

    // Sem cópia/movimento: sem estado mutável, mas o adapter não deve ser
    // duplicado por engano (Rule of Five explícito — não-copiável).
    ArmazenamentoSeguroKeychain(const ArmazenamentoSeguroKeychain&) = delete;
    ArmazenamentoSeguroKeychain& operator=(const ArmazenamentoSeguroKeychain&) = delete;
    ArmazenamentoSeguroKeychain(ArmazenamentoSeguroKeychain&&) = delete;
    ArmazenamentoSeguroKeychain& operator=(ArmazenamentoSeguroKeychain&&) = delete;

    [[nodiscard]] std::expected<void, ErroArmazenamento> armazenar(const QString& chave,
                                                                   const QString& segredo) override;

    [[nodiscard]] std::expected<std::optional<QString>, ErroArmazenamento>
    recuperar(const QString& chave) override;

    [[nodiscard]] std::expected<void, ErroArmazenamento> remover(const QString& chave) override;

    /// true se há backend de keyring acessível nesta sessão. Nunca lança.
    [[nodiscard]] bool disponivel() const override;

    /// Namespace de chaves no keyring (Secret Service "collection" / KWallet "folder").
    static constexpr const char* kService = "voice-medical-transcriber";
};
