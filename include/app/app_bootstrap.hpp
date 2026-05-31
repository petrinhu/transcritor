#pragma once

#include <map>
#include <memory>

// Portas (Foundation) — o composition root devolve abstrações, não concretos (DIP).
#include "foundation/IFoundation.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/IAliasMapCache.hpp"
#include "foundation/IGerenciadorDicionario.hpp"

class IFormatador;     // utils/iformatador.hpp — incluído no .cpp
class ICriptografia;   // foundation/ICriptografia.hpp — incluído no .cpp

/**
 * @class AppBootstrap
 * @brief Composition root da aplicação (W5 ID-185 Fase 1).
 *
 * Camada: App (raiz de composição — acima de Frontend; conhece todas as camadas
 * para fazer o wiring, mas não contém lógica de domínio nem de UI).
 *
 * Responsabilidade ÚNICA: montar o grafo de objetos da infraestrutura —
 *   - Foundation + EngineRegistry (engines STT registrados e congelados);
 *   - chave-mestra resolvida do keystore do SO (ChaveMestra::doProcesso);
 *   - banco SQLite cifrado + cache LRU de alias, ligados à Foundation;
 *   - GerenciadorDicionario;
 *   - Criptografia de backup (mesma chave-mestra);
 *   - 5 formatadores de exportação (MD, SRT, TXT, JSON, PDF).
 *
 * Esta lógica vivia no construtor de JanelaPrincipal, acoplando UI a infra. Agora
 * o main() monta o bootstrap e INJETA os ponteiros na janela. Todos os acessores
 * devolvem ponteiros NÃO-owning: o AppBootstrap permanece dono (via PIMPL) por
 * toda a vida do processo. O AppBootstrap deve sobreviver à JanelaPrincipal —
 * em main() declare o bootstrap ANTES da janela.
 *
 * Tempo de vida (LGPD/ID-231): a chave-mestra em texto claro usada para abrir o
 * banco é zerada (OPENSSL_cleanse) ainda dentro de montar(), assim que cumpre seu
 * papel — não fica residente no AppBootstrap.
 */
class AppBootstrap {
public:
    AppBootstrap();
    ~AppBootstrap();

    AppBootstrap(const AppBootstrap&)            = delete;
    AppBootstrap& operator=(const AppBootstrap&) = delete;

    /**
     * @brief Monta o grafo de objetos. Idempotente (2ª chamada = no-op).
     * @return true se o banco abriu (infra pronta); false se a chave-mestra é
     *         inacessível (keyring fora) e o banco não pôde ser aberto. Mesmo em
     *         false, Foundation/formatadores/dicionário ficam montados e a UI pode
     *         abrir em modo degradado (decisão do líder, W5).
     */
    bool montar();

    /** true se a última montar() abriu o banco com sucesso. */
    [[nodiscard]] bool ok() const;

    // ── Acessores — ponteiros NÃO-owning (AppBootstrap continua dono) ──────────
    [[nodiscard]] IFoundation*            foundation()   const;
    [[nodiscard]] IRepositorioSessao*     repoSessao()   const;
    [[nodiscard]] IAliasMapCache*         aliasCache()   const;
    [[nodiscard]] IGerenciadorDicionario* dicionario()   const;
    [[nodiscard]] ICriptografia*          criptoBackup() const;

    /** Mapa índice→formatador de exportação (não-owning sobre os unique_ptr internos). */
    std::map<int, std::unique_ptr<IFormatador>>& formatadores();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
