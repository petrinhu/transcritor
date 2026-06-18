#include <QCoreApplication>
#include <QFile>
#include <QMap>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVector>
#include <QtTest/QtTest>
#include <map>
#include <memory>

// RED: este header ainda NÃO existe → o arquivo não compila → RED confirmado.
#include "app/controlador_export.hpp"

#include "foundation/segmento_transcricao.hpp"
#include "utils/formatador_markdown.hpp"
#include "utils/formatador_srt.hpp"
#include "utils/formatador_txt.hpp"
#include "utils/iformatador.hpp"

/**
 * @file test_controlador_export.cpp
 * @brief TDD do ControladorExport (W5 ID-185 Fase 2).
 *
 * O ControladorExport extrai a LÓGICA de exportação (formatar → mascarar PII →
 * escrever arquivo) que morava em JanelaPrincipal::exportarTranscricao(),
 * acoplando UI a formatação/persistência. Os diálogos LGPD e o QFileDialog
 * permanecem na janela (UI pura); o controlador recebe o path de destino já
 * resolvido e devolve std::expected<QString, ErroExport>.
 *
 * Estes testes NÃO dependem de QSettings, keyring, áudio ou widgets — operam
 * sobre dados e arquivos em QTemporaryDir, então rodam determinísticos no ctest
 * headless (QT_QPA_PLATFORM=offscreen).
 */
class TestControladorExport : public QObject {
    Q_OBJECT

private:
    // Constrói o mesmo conjunto de formatadores do AppBootstrap (índices estáveis):
    // 0=MD, 1=SRT, 2=TXT. (JSON/PDF não são exercitados aqui — cobertos em suas
    // próprias suites; o controlador é agnóstico ao índice.)
    static std::map<int, std::unique_ptr<IFormatador>> montarFormatadores() {
        std::map<int, std::unique_ptr<IFormatador>> fmts;
        fmts[0] = std::make_unique<FormatadorMarkdown>();
        fmts[1] = std::make_unique<FormatadorSRT>();
        fmts[2] = std::make_unique<FormatadorTXT>();
        return fmts;
    }

    static QVector<SegmentoTranscricao> segmentosFixos() {
        QVector<SegmentoTranscricao> segs;
        // ts_ms fixos (não currentDateTime) → asserts de timestamp determinísticos.
        segs.push_back(SegmentoTranscricao{.ts_ms = 5000,
                                           .falante_id = "pessoa_0",
                                           .texto = "Pressao 120 por 80.",
                                           .confianca = 0.9f});
        segs.push_back(SegmentoTranscricao{
            .ts_ms = 8000, .falante_id = "pessoa_1", .texto = "Doi aqui.", .confianca = 0.8f});
        return segs;
    }

    static QString lerArquivo(const QString& path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return {};
        QTextStream in(&f);
        return in.readAll();
    }

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("ControladorExportTest");
    }

    /**
     * @brief Exportar em Markdown grava o arquivo com o conteúdo do FormatadorMarkdown.
     *
     * Critério: o path retornado existe e o conteúdo contém o cabeçalho "#" do MD
     * e os textos dos segmentos formatados (não o textoFallback).
     */
    void tdd_exportMarkdownTextoCorreto() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString destino = dir.filePath("saida.md");

        QMap<QString, QString> aliases;
        aliases["pessoa_0"] = "Dr. Silva";
        aliases["pessoa_1"] = "Paciente";

        auto r = ctrl.exportar(segmentosFixos(), aliases, /*idFormato=*/0,
                               /*textoFallback=*/"NAO_DEVE_APARECER", destino);
        QVERIFY2(r.has_value(), "exportar() em MD deveria suceder");
        QCOMPARE(r.value(), destino);

        const QString conteudo = lerArquivo(destino);
        QVERIFY(conteudo.contains("# "));                 // cabeçalho Markdown
        QVERIFY(conteudo.contains("Dr. Silva"));          // alias resolvido
        QVERIFY(conteudo.contains("Pressao 120"));        // texto do segmento
        QVERIFY(!conteudo.contains("NAO_DEVE_APARECER")); // fallback não usado quando há segmentos
    }

    /**
     * @brief Exportar em SRT grava blocos numerados com timecodes "hh:mm:ss,zzz".
     */
    void tdd_exportSRTFormatado() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString destino = dir.filePath("saida.srt");

        QMap<QString, QString> aliases;
        auto r = ctrl.exportar(segmentosFixos(), aliases, /*idFormato=*/1,
                               /*textoFallback=*/"", destino);
        QVERIFY2(r.has_value(), "exportar() em SRT deveria suceder");

        const QString conteudo = lerArquivo(destino);
        QVERIFY(conteudo.contains("1\n")); // índice do 1º bloco
        QVERIFY(conteudo.contains(
            "00:00:00,000 --> 00:00:03,000"));   // relativo: 1o seg (ts=5000)=0, 2o (ts=8000)=3000
        QVERIFY(conteudo.contains("Doi aqui.")); // texto do 2º segmento
    }

    /**
     * @brief Sem segmentos, o controlador grava o textoFallback (texto livre do editor).
     *
     * Critério: quando segmentos está vazio, NÃO há formatação por IFormatador;
     * o conteúdo gravado é o textoFallback CRU (sem mascaramento de PII --
     * ID-369, decisão do líder 2026-06-18).
     */
    void tdd_exportTextoFallback() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString destino = dir.filePath("fallback.txt");

        auto r = ctrl.exportar(/*segmentos=*/{}, /*aliases=*/{}, /*idFormato=*/2,
                               /*textoFallback=*/"Texto livre do editor.", destino);
        QVERIFY2(r.has_value(), "exportar() com fallback deveria suceder");

        const QString conteudo = lerArquivo(destino);
        QVERIFY(conteudo.contains("Texto livre do editor."));
    }

    /**
     * @brief PII estruturada (CPF) aparece em claro no arquivo exportado (ID-369).
     *
     * Critério: o CPF presente no texto do segmento DEVE ser preservado no arquivo
     * exportado -- ID-369 (decisão do líder 2026-06-18): export NÃO mascara PII;
     * destino é LLM externa que precisa do contexto; disco LUKS + sessão travada =
     * risco-mínimo aceito. MascaradorPII continua ativo apenas no Logger (ID-151).
     */
    void tdd_piiPreservadaNoExport() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString destino = dir.filePath("pii_preservada.txt");

        const QString cpf = "123.456.789-09";
        QVector<SegmentoTranscricao> segs;
        segs.push_back(SegmentoTranscricao{.ts_ms = 1000,
                                           .falante_id = "pessoa_1",
                                           .texto = "Meu CPF e " + cpf,
                                           .confianca = 1.0f});

        auto r = ctrl.exportar(segs, /*aliases=*/{}, /*idFormato=*/2,
                               /*textoFallback=*/"", destino);
        QVERIFY2(r.has_value(), "exportar() deveria suceder");

        const QString conteudo = lerArquivo(destino);
        QVERIFY2(conteudo.contains(cpf),
                 "CPF foi mascarado no export -- ID-369 exige texto cru (sem mascara)");
    }

    /**
     * @brief Path de destino vazio é rejeitado com ErroExport::PathVazio.
     */
    void tdd_pathVazioRejeitado() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        auto r = ctrl.exportar(segmentosFixos(), /*aliases=*/{}, /*idFormato=*/0,
                               /*textoFallback=*/"", /*pathDestino=*/"");
        QVERIFY2(!r.has_value(), "path vazio deveria falhar");
        QCOMPARE(r.error(), ErroExport::PathVazio);
    }

    /**
     * @brief Sem segmentos E sem textoFallback → ErroExport::SemConteudo.
     */
    void tdd_semConteudoRejeitado() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        auto r = ctrl.exportar(/*segmentos=*/{}, /*aliases=*/{}, /*idFormato=*/0,
                               /*textoFallback=*/"", dir.filePath("vazio.md"));
        QVERIFY2(!r.has_value(), "conteúdo vazio deveria falhar");
        QCOMPARE(r.error(), ErroExport::SemConteudo);
    }

    /**
     * @brief Diretório de destino inexistente → ErroExport::FalhaEscrita.
     */
    void tdd_falhaEscritaDiretorioInexistente() {
        auto fmts = montarFormatadores();
        ControladorExport ctrl(&fmts);

        const QString destino = "/caminho/que/nao/existe/saida.md";
        auto r = ctrl.exportar(segmentosFixos(), /*aliases=*/{}, /*idFormato=*/0,
                               /*textoFallback=*/"", destino);
        QVERIFY2(!r.has_value(), "escrita em diretório inexistente deveria falhar");
        QCOMPARE(r.error(), ErroExport::FalhaEscrita);
    }
};

QTEST_MAIN(TestControladorExport)
#include "test_controlador_export.moc"
