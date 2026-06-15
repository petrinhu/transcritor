/**
 * @file test_gerenciador_prompts.cpp
 * @brief Suite unitária do GerenciadorPrompts (Middleware, W4 ID-204).
 *
 * O GerenciadorPrompts fornece o "initial prompt" contextual de cada
 * especialidade para condicionar o Whisper a vocabulário médico. O contrato
 * observável testado aqui:
 *   - todo prompt de especialidade existente é não-vazio;
 *   - especialidade desconhecida (cast inválido) NÃO crasha e cai no default
 *     (Especialidade::Geral) — fail-safe, nunca retorna QString nulo;
 *   - obterPrompt é idempotente (sem estado mutável entre chamadas);
 *   - listarEspecialidades() expõe a lista de nomes para a UI;
 *   - nenhum prompt termina com '\n' excedente (newline final quebraria o
 *     contexto/encoding do Whisper, que concatena prompt + áudio decodificado).
 *
 * É lógica pura: sem hardware, sem QSettings, sem I/O — QTEST_GUILESS_MAIN basta
 * e nenhum init()/cleanup() é necessário (cada GerenciadorPrompts é construído
 * no próprio teste; o estado vive só no objeto local, sem vazamento entre casos).
 *
 * NOTA SOBRE FILOSOFIA (regra do projeto): onde o "esperado" da tarefa diverge
 * do código REAL, o teste assere o REAL e documenta a divergência como "GAP"
 * (vira item de TODO) em vez de mascarar um defeito com um assert acomodado.
 *
 * GAP-1 (ID-204): a tarefa pediu um caso para "Especialidade::Pneumologia", mas
 * esse valor NÃO existe no enum (include/middleware/gerenciador_prompts.hpp:15).
 * O enum tem 10 valores: Geral, Cardiologia, Neurologia, Psiquiatria, Ortopedia,
 * Pediatria, Cirurgia, Ginecologia, Dermatologia, Oftalmologia. Não inventamos
 * um enumerador que não compila; o "segundo prompt de especialidade real
 * não-vazio" é coberto por Neurologia, e Pneumologia fica registrada como GAP de
 * cobertura de especialidade (candidata a TODO se for clinicamente desejada).
 *
 * GAP-2 (ID-204): a tarefa pediu para validar newline excessivo "nos prompts de
 * listarEspecialidades()", mas listarEspecialidades() devolve NOMES DE UI
 * (ex.: "Clínica Geral"), não os prompts (gerenciador_prompts.cpp:74). O alvo
 * correto da invariante de newline são os PROMPTS — então iteramos sobre todos
 * os valores do enum chamando obterPrompt(). listarEspecialidades() tem seu
 * próprio teste de cardinalidade (tdd_listarEspecialidadesNaoVazia).
 */

#include "middleware/gerenciador_prompts.hpp"
#include <QString>
#include <QStringList>
#include <QtTest>

class TestGerenciadorPrompts : public QObject {
    Q_OBJECT

    using Especialidade = GerenciadorPrompts::Especialidade;

    // Cobertura completa do enum (10 valores) — fonte única para os testes que
    // varrem "todas as especialidades". Se um enumerador for adicionado/removido,
    // atualizar AQUI mantém os testes de invariante alinhados ao contrato.
    static QList<Especialidade> todasEspecialidades() {
        return {
            Especialidade::Geral,        Especialidade::Cardiologia, Especialidade::Neurologia,
            Especialidade::Psiquiatria,  Especialidade::Ortopedia,   Especialidade::Pediatria,
            Especialidade::Cirurgia,     Especialidade::Ginecologia, Especialidade::Dermatologia,
            Especialidade::Oftalmologia,
        };
    }

private slots:

    // ─── Prompts de especialidade existem e são não-vazios ────────────────────

    void tdd_promptEspecialidadeCardiologiaNaoVazio() {
        // arrange
        GerenciadorPrompts gp;

        // act
        const QString prompt = gp.obterPrompt(Especialidade::Cardiologia);

        // assert
        QVERIFY2(!prompt.isEmpty(), "Prompt de Cardiologia veio vazio — o Whisper perderia o "
                                    "vocabulário cardiológico de contexto.");
    }

    // GAP-1: Especialidade::Pneumologia NÃO existe no enum (ver cabeçalho).
    // Cobrimos o intento — "segundo prompt de especialidade real não-vazio" —
    // com Neurologia, que existe. Pneumologia fica como GAP de cobertura.
    void tdd_promptEspecialidadeNeurologiaNaoVazio() {
        // arrange
        GerenciadorPrompts gp;

        // act
        const QString prompt = gp.obterPrompt(Especialidade::Neurologia);

        // assert
        QVERIFY2(!prompt.isEmpty(), "Prompt de Neurologia veio vazio (substituto de Pneumologia, "
                                    "que não existe no enum — GAP-1 no cabeçalho).");
    }

    // ─── Fail-safe: especialidade desconhecida cai no default, sem crashar ────

    void tdd_promptDesconhecidoRetornaDefault() {
        // arrange — não há enumerador "Desconhecido"/"Geral-inválido"; forçamos
        // um valor FORA do range do enum. obterPrompt usa QMap::value(esp,
        // m_prompts[Geral]) (gerenciador_prompts.cpp:71): a chave 9999 não
        // existe → retorna o default (prompt de Geral). Comportamento esperado:
        // não crasha, string não-nula e idêntica ao prompt Geral.
        GerenciadorPrompts gp;
        const auto invalida = static_cast<Especialidade>(9999);

        // act
        const QString prompt = gp.obterPrompt(invalida);

        // assert
        QVERIFY2(!prompt.isNull(), "Especialidade fora do range retornou QString nulo — o "
                                   "fallback deveria entregar o prompt default (Geral).");
        QVERIFY2(!prompt.isEmpty(), "Fallback de especialidade desconhecida veio vazio — esperado "
                                    "o prompt default (Geral) não-vazio.");
        QCOMPARE(prompt, gp.obterPrompt(Especialidade::Geral));
    }

    // ─── Idempotência: prompt não tem estado mutável ─────────────────────────

    void tdd_promptEstavelEntreChamadas() {
        // arrange
        GerenciadorPrompts gp;

        // act — três leituras da MESMA especialidade
        const QString p1 = gp.obterPrompt(Especialidade::Psiquiatria);
        const QString p2 = gp.obterPrompt(Especialidade::Psiquiatria);
        const QString p3 = gp.obterPrompt(Especialidade::Psiquiatria);

        // assert — obterPrompt é const e lê de um QMap imutável após o ctor;
        // chamadas repetidas devem ser bit-a-bit idênticas (sem RNG/relógio).
        QCOMPARE(p1, p2);
        QCOMPARE(p2, p3);
        QVERIFY2(!p1.isEmpty(), "Prompt estável porém vazio não tem utilidade.");
    }

    // ─── listarEspecialidades(): cardinalidade mínima para a UI ──────────────

    void tdd_listarEspecialidadesNaoVazia() {
        // act
        const QStringList nomes = GerenciadorPrompts::listarEspecialidades();

        // assert — a UI precisa de pelo menos um par de opções para o seletor.
        QVERIFY2(nomes.size() >= 2,
                 qPrintable(QStringLiteral("listarEspecialidades() retornou %1 "
                                           "entradas; esperado >= 2 para popular "
                                           "o seletor da UI.")
                                .arg(nomes.size())));
        // Reforço: nenhum nome de UI vazio (item em branco no combo é defeito).
        for (const QString& nome : nomes) {
            QVERIFY2(!nome.trimmed().isEmpty(),
                     "listarEspecialidades() contém um nome vazio/em branco.");
        }
    }

    // ─── Invariante de formatação: sem newline final excedente ───────────────

    // GAP-2 (ver cabeçalho): o alvo correto são os PROMPTS, não os nomes de UI
    // de listarEspecialidades(). Varremos todos os valores do enum.
    void tdd_promptNaoContemNewlineExcessivo() {
        // arrange
        GerenciadorPrompts gp;

        // act + assert — para cada especialidade, o prompt não pode terminar em
        // '\n' (nem espaços/CR antes do fim que indiquem newline pendurada). Um
        // '\n' no fim do initial prompt contamina a fronteira prompt↔áudio no
        // Whisper. Newlines NO MEIO são legítimos e não são testados aqui.
        for (const Especialidade esp : todasEspecialidades()) {
            const QString prompt = gp.obterPrompt(esp);
            const int codigo = static_cast<int>(esp);

            QVERIFY2(!prompt.isEmpty(), qPrintable(QStringLiteral("Prompt vazio para especialidade "
                                                                  "de código %1.")
                                                       .arg(codigo)));

            QVERIFY2(!prompt.endsWith(QLatin1Char('\n')),
                     qPrintable(QStringLiteral("Prompt da especialidade %1 "
                                               "termina com '\\n' excedente — "
                                               "quebraria o contexto do Whisper.")
                                    .arg(codigo)));

            // Também rejeita '\r' final (CRLF) e newline mascarada por espaços
            // à direita: o prompt limpo (sem trailing whitespace) deve coincidir
            // com o prompt cru — garante que não há '\n'/'\r'/espaço pendurado.
            QVERIFY2(!prompt.endsWith(QLatin1Char('\r')),
                     qPrintable(QStringLiteral("Prompt da especialidade %1 "
                                               "termina com '\\r' (CRLF).")
                                    .arg(codigo)));

            QString semTrailing = prompt;
            while (!semTrailing.isEmpty() && (semTrailing.back() == QLatin1Char(' ') ||
                                              semTrailing.back() == QLatin1Char('\t'))) {
                semTrailing.chop(1);
            }
            QVERIFY2(!semTrailing.endsWith(QLatin1Char('\n')) &&
                         !semTrailing.endsWith(QLatin1Char('\r')),
                     qPrintable(QStringLiteral("Prompt da especialidade %1 tem "
                                               "newline mascarada por espaços "
                                               "no fim.")
                                    .arg(codigo)));
        }
    }
};

QTEST_GUILESS_MAIN(TestGerenciadorPrompts)
#include "test_gerenciador_prompts.moc"
