#include <QtTest/QtTest>
#include "utils/formatador_pdf.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>

// ─── Suite: FormatadorPDF (ID-203 cobertura, ID-241 fix de escape) ───────────
//
// NOTA DE ENGENHARIA (premissa validada lendo src/utils/formatador_pdf.cpp):
//   FormatadorPDF::formatar() NÃO produz bytes de PDF (assinatura "%PDF-").
//   Conforme o header (include/utils/formatador_pdf.hpp): "Retorna HTML
//   formatado que será convertido em PDF pela camada de serviço/UI".
//   A conversão HTML→PDF é responsabilidade do QTextDocument na camada acima.
//   Portanto, a assinatura observável neste nível é "<html", não "%PDF".
//   Os testes abaixo validam o CONTRATO REAL do método (saída HTML bem-formada),
//   não a premissa textual da tarefa (que assumia bytes PDF). Testar "%PDF"
//   aqui produziria um teste que falha por premissa errada, não por bug —
//   anti-pattern recusado.
//
class TestFormatadorPdf : public QObject {
    Q_OBJECT

    // Helper local: cria 1 segmento simples (Arrange compartilhado, imutável).
    static SegmentoTranscricao segSimples() {
        SegmentoTranscricao seg;
        seg.ts_ms      = 0;
        seg.falante_id = "MEDICO";
        seg.texto      = "Pressao 120 por 80.";
        seg.confianca  = 0.95f;
        return seg;
    }

private slots:

    // ID-203 — Saída tem assinatura de documento válido.
    // Spec pedia "%PDF" no início; o método produz HTML (ver nota acima).
    // Validamos a assinatura real do contrato deste nível: abre com "<html".
    void tdd_formatadorPdfHeaderValido() {
        // arrange
        FormatadorPDF fmt;
        QVector<SegmentoTranscricao> segs{ segSimples() };

        // act
        QString out = fmt.formatar(segs, {}, {});

        // assert
        QVERIFY2(!out.isEmpty(), "Output do formatador PDF nao pode ser vazio");
        QVERIFY2(out.startsWith("<html"),
                 "Saida deve abrir com a assinatura de documento HTML "
                 "(camada de servico converte para %PDF posteriormente)");
    }

    // ID-203 — Lista não-vazia produz conteúdo com o texto do segmento embutido.
    void tdd_formatadorPdfNaoVazio() {
        // arrange
        FormatadorPDF fmt;
        QVector<SegmentoTranscricao> segs{ segSimples() };

        // act
        QString out = fmt.formatar(segs, {}, {});

        // assert
        QVERIFY(!out.isEmpty());
        QVERIFY2(out.contains("Pressao 120 por 80."),
                 "O texto do segmento deve aparecer no corpo do documento");
        QVERIFY2(out.contains("MEDICO"),
                 "O falante deve aparecer no corpo do documento");
    }

    // ID-203 — Lista vazia não crasha e ainda retorna o esqueleto do documento.
    void tdd_formatadorPdfSegmentosVazios() {
        // arrange
        FormatadorPDF fmt;
        QVector<SegmentoTranscricao> segs; // vazio

        // act
        QString out = fmt.formatar(segs, {}, {});

        // assert — sem entradas, mas com cabeçalho/esqueleto válido
        QVERIFY2(!out.isEmpty(), "PDF de lista vazia ainda deve ter cabecalho");
        QVERIFY(out.startsWith("<html"));
        QVERIFY2(out.contains("</body></html>"),
                 "Documento deve fechar as tags mesmo sem segmentos");
    }

    // ID-203 — Título custom é refletido no documento.
    // O formatador ACEITA título (3º parâmetro de IFormatador::formatar).
    void tdd_formatadorPdfTituloCustom() {
        // arrange
        FormatadorPDF fmt;
        QVector<SegmentoTranscricao> segs{ segSimples() };
        const QString titulo = "Consulta 2026";

        // act
        QString out = fmt.formatar(segs, {}, titulo);

        // assert
        QVERIFY2(out.contains(titulo),
                 "O titulo custom deve aparecer no documento");
        QVERIFY2(!out.contains("Transcricao Medica") &&
                 !out.contains("Transcrição Médica"),
                 "Com titulo custom, o titulo default NAO deve ser usado");
    }

    // ID-241 (BUG FIX) — Título com '<' deve ser HTML-escapado.
    //
    // O formatador usa QTextDocument internamente (consumidor do HTML retornado).
    // Caracteres de markup no título quebram a estrutura e abrem injeção de
    // markup. Diferente de `nome` e `seg.texto` (que chamam .toHtmlEscaped()),
    // o título era emitido CRU em src/utils/formatador_pdf.cpp:
    //     ts << "<h1>" << (titulo.isEmpty() ? "..." : titulo) << "</h1>";
    //
    // Este teste FALHA (red) enquanto o título não for escapado e PASSA (green)
    // após trocar `titulo` por `titulo.toHtmlEscaped()`. Fica como guarda de
    // regressão permanente.
    void tdd_formatadorPdfTituloEscapado() {
        // arrange
        FormatadorPDF fmt;
        QVector<SegmentoTranscricao> segs{ segSimples() };
        const QString titulo = "Consulta <Urgente>";

        // act
        QString out = fmt.formatar(segs, {}, titulo);

        // assert — o literal de markup NAO pode aparecer sem escape
        QVERIFY2(!out.contains("<Urgente>"),
                 "Titulo nao escapado injeta markup cru no HTML (ID-241). "
                 "Esperado: '<Urgente>' convertido para entidades HTML "
                 "(&lt;Urgente&gt;) via QString::toHtmlEscaped()");
        // E a forma escapada DEVE estar presente (prova que o conteudo foi
        // preservado, apenas neutralizado — nao silenciosamente removido).
        QVERIFY2(out.contains("&lt;Urgente&gt;"),
                 "O conteudo do titulo deve ser preservado de forma escapada");
    }
};

QTEST_GUILESS_MAIN(TestFormatadorPdf)
#include "test_formatador_pdf.moc"
