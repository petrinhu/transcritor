#include "utils/criptografia.hpp"
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/core_names.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <QFile>
#include <QDebug>
#include <cstring>

namespace {
    const int AES_KEY_SIZE = 32; // 256 bits
    const int IV_SIZE = 12;      // 96 bits recomendado para GCM
    const int TAG_SIZE = 16;     // 128 bits para tag de autenticação
}

Criptografia::Criptografia() {
    // SHA256("") — chave neutra; Foundation define a chave real em iniciarSessao() (ID-05)
    setChaveMestre(QString{});
}

Criptografia::~Criptografia() {
    // ID-147: zera chave AES da heap antes de liberar — evita janela de exposição em memória
    if (!chave_.isEmpty()) OPENSSL_cleanse(chave_.data(), chave_.size());
}

void Criptografia::setChaveMestre(const QString& chave) {
    chave_ = gerarChaveDerivada(chave);
}

QByteArray Criptografia::gerarChaveDerivada(const QString& raw) {
    // HKDF-SHA256: KDF correto para "expand key material" (CONTRACT.md §8.3, ID-90)
    // SHA-256 direto era incorreto — sem domain separation, sem info binding.
    // HKDF adiciona contexto "transcritor-aes-key" que isola este uso de outros derivados.
    QByteArray ikm = raw.toUtf8();
    QByteArray output(AES_KEY_SIZE, 0);

    EVP_KDF* hkdf = EVP_KDF_fetch(nullptr, "HKDF", nullptr);
    if (!hkdf) {
        qCritical() << "Criptografia: EVP_KDF_fetch(HKDF) falhou";
        return output;
    }

    EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(hkdf);
    EVP_KDF_free(hkdf);
    if (!ctx) {
        qCritical() << "Criptografia: EVP_KDF_CTX_new falhou";
        return output;
    }

    const char* digest = "SHA256";
    const char* info = "transcritor-aes-key";

    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(
            OSSL_KDF_PARAM_DIGEST,
            const_cast<char*>(digest), 0),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_KEY,
            const_cast<char*>(ikm.constData()),
            static_cast<size_t>(ikm.size())),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_INFO,
            const_cast<char*>(info),
            std::strlen(info)),
        OSSL_PARAM_construct_end()
    };

    // ID-170: checar retorno — falha silenciosa deixaria output zerado (chave fraca).
    if (EVP_KDF_derive(ctx,
            reinterpret_cast<unsigned char*>(output.data()),
            static_cast<size_t>(AES_KEY_SIZE),
            params) != 1) {
        EVP_KDF_CTX_free(ctx);
        qCritical() << "Criptografia: EVP_KDF_derive(HKDF) falhou — chave zerada, abortando";
        output.fill(0);
        return output;  // fail-secure: retorna buffer zerado; chamador não deve usar
    }
    EVP_KDF_CTX_free(ctx);

    return output;
}

std::expected<QByteArray, ErroCripto> Criptografia::criptografarTexto(const QString& texto) {
    // Texto → UTF-8 é correto AQUI (a entrada é texto). O núcleo opera em bytes.
    return cifrarBytes(texto.toUtf8());
}

std::expected<QByteArray, ErroCripto> Criptografia::cifrarBytes(const QByteArray& plaintext) {
    QByteArray iv(IV_SIZE, 0);
    // ID-170: IV/nonce do GCM — entropia falha → IV zero → nonce-reuse catastrófico
    // (mesma chave+IV vaza XOR de plaintexts e quebra a autenticação). Fail-secure.
    if (RAND_bytes(reinterpret_cast<unsigned char*>(iv.data()), IV_SIZE) != 1) {
        qCritical() << "Criptografia: RAND_bytes(IV) falhou — cifra abortada (fail-secure)";
        return std::unexpected(ErroCripto::EntropiaIndisponivel);
    }

    QByteArray ciphertext(plaintext.size(), 0);
    int len = 0;
    unsigned char tag[TAG_SIZE];

    // ID-147: checar cada EVP call — falha em qualquer passo aborta (fail-secure)
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) { qCritical() << "Criptografia: EVP_CIPHER_CTX_new falhou"; return std::unexpected(ErroCripto::ChaveInvalida); }

    auto cleanup = [&]() { EVP_CIPHER_CTX_free(ctx); };

    if (!EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr)) {
        cleanup(); qCritical() << "Criptografia: EncryptInit_ex(cipher) falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_SIZE, nullptr)) {
        cleanup(); qCritical() << "Criptografia: SET_IVLEN falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_EncryptInit_ex(ctx, nullptr, nullptr,
                            reinterpret_cast<const unsigned char*>(chave_.constData()),
                            reinterpret_cast<const unsigned char*>(iv.constData()))) {
        cleanup(); qCritical() << "Criptografia: EncryptInit_ex(key+iv) falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()), &len,
                           reinterpret_cast<const unsigned char*>(plaintext.constData()),
                           static_cast<int>(plaintext.size()))) {
        cleanup(); qCritical() << "Criptografia: EncryptUpdate falhou"; return std::unexpected(ErroCripto::AutenticacaoFalhou);
    }
    int finalLen = 0;
    if (!EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()) + len, &finalLen)) {
        cleanup(); qCritical() << "Criptografia: EncryptFinal_ex falhou"; return std::unexpected(ErroCripto::AutenticacaoFalhou);
    }
    ciphertext.resize(len + finalLen);

    if (!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, TAG_SIZE, tag)) {
        cleanup(); qCritical() << "Criptografia: GET_TAG falhou"; return std::unexpected(ErroCripto::AutenticacaoFalhou);
    }
    cleanup();

    // Formato: IV (12) + TAG (16) + Ciphertext
    QByteArray result;
    result.append(iv);
    result.append(reinterpret_cast<const char*>(tag), TAG_SIZE);
    result.append(ciphertext);
    return result;
}

std::expected<QString, ErroCripto> Criptografia::descriptografarTexto(const QByteArray& dados) {
    auto bytes = decifrarBytes(dados);
    if (!bytes) return std::unexpected(bytes.error());
    // ID-238: bytes pode ser legitimamente vazio (plaintext "") — o valor está presente,
    // não é confundível com falha. UTF-8 aqui é correto: o resultado contratado é texto.
    QString resultado = QString::fromUtf8(bytes->constData(), bytes->size());
    if (!bytes->isEmpty()) OPENSSL_cleanse(bytes->data(), bytes->size());  // zera PII decifrada
    return resultado;
}

std::expected<QByteArray, ErroCripto> Criptografia::decifrarBytes(const QByteArray& dados) {
    // ID-238: dados < IV+TAG não é "plaintext vazio" — é entrada malformada (sem blob
    // cifrado). FormatoInvalido distingue isso de Ok("") (plaintext vazio legítimo).
    if (dados.size() < IV_SIZE + TAG_SIZE) return std::unexpected(ErroCripto::FormatoInvalido);

    QByteArray iv = dados.left(IV_SIZE);
    QByteArray tag = dados.mid(IV_SIZE, TAG_SIZE);
    QByteArray ciphertext = dados.mid(IV_SIZE + TAG_SIZE);

    QByteArray plaintext(ciphertext.size(), 0);
    int len = 0;
    int plaintext_len = 0;

    // ID-168: checar CADA EVP call (espelha criptografarTexto). Sem isso, ctx nulo
    // ou init falho levava a UB/crash; agora qualquer falha é fail-secure → unexpected.
    // O buffer de plaintext (PII parcial) é zerado em toda saída (OPENSSL_cleanse).
    auto limparPlaintext = [&]() {
        if (!plaintext.isEmpty()) OPENSSL_cleanse(plaintext.data(), plaintext.size());
    };

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) {
        qCritical() << "Criptografia: EVP_CIPHER_CTX_new (decrypt) falhou";
        limparPlaintext(); return std::unexpected(ErroCripto::ChaveInvalida);
    }
    auto cleanup = [&]() { EVP_CIPHER_CTX_free(ctx); limparPlaintext(); };

    if (!EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr)) {
        cleanup(); qCritical() << "Criptografia: DecryptInit_ex(cipher) falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, IV_SIZE, nullptr)) {
        cleanup(); qCritical() << "Criptografia: SET_IVLEN (decrypt) falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_DecryptInit_ex(ctx, nullptr, nullptr,
                            reinterpret_cast<const unsigned char*>(chave_.constData()),
                            reinterpret_cast<const unsigned char*>(iv.constData()))) {
        cleanup(); qCritical() << "Criptografia: DecryptInit_ex(key+iv) falhou"; return std::unexpected(ErroCripto::ChaveInvalida);
    }
    if (!EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(plaintext.data()), &len,
                           reinterpret_cast<const unsigned char*>(ciphertext.constData()),
                           static_cast<int>(ciphertext.size()))) {
        cleanup(); qCritical() << "Criptografia: DecryptUpdate falhou"; return std::unexpected(ErroCripto::AutenticacaoFalhou);
    }
    plaintext_len = len;

    if (!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, TAG_SIZE,
                             const_cast<unsigned char*>(reinterpret_cast<const unsigned char*>(tag.constData())))) {
        cleanup(); qCritical() << "Criptografia: SET_TAG falhou"; return std::unexpected(ErroCripto::AutenticacaoFalhou);
    }

    int ret = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(plaintext.data()) + len, &len);
    EVP_CIPHER_CTX_free(ctx);

    if (ret > 0) {
        plaintext_len += len;
        // ID-238: plaintext pode ser legitimamente "" (plaintext_len == 0). O expected
        // carrega esse valor presente — NÃO é confundível com falha de autenticação.
        // ID-180: bytes puros (sem travessia UTF-8). Cópia explícita do tamanho real
        // (constructor copia os bytes para o QByteArray de retorno), depois zera o
        // buffer de trabalho — o caller recebe a PII íntegra; nada sobra na heap local.
        QByteArray resultado(plaintext.constData(), plaintext_len);
        limparPlaintext();  // zera a PII decifrada do buffer de trabalho
        return resultado;
    }
    // ID-168/238: tag GCM rejeitada (adulteração/corrupção/chave errada) → erro tipado,
    // jamais "" silencioso. O chamador distingue tamper de plaintext vazio por construção.
    qWarning() << "Criptografia: Falha na autenticação GCM (Tag inválida)";
    limparPlaintext();
    return std::unexpected(ErroCripto::AutenticacaoFalhou);
}

std::expected<void, ErroCripto> Criptografia::criptografarArquivo(const QString& origem, const QString& destino) {
    QFile fIn(origem);
    // Sem fonte legível não há blob a cifrar: FormatoInvalido (espelha "dados < IV+TAG").
    if (!fIn.open(QFile::ReadOnly)) return std::unexpected(ErroCripto::FormatoInvalido);

    QByteArray content = fIn.readAll();
    fIn.close();

    // ID-180: cifra os bytes EXATOS do arquivo. NUNCA via QString::fromUtf8 — bytes
    // não-UTF8 (áudio, qualquer binário) virariam U+FFFD/seriam descartados, corrompendo
    // o conteúdo de forma irreversível e silenciosa.
    auto enc = cifrarBytes(content);
    if (content.isEmpty() == false) OPENSSL_cleanse(content.data(), content.size()); // pode ser PII
    if (!enc) return std::unexpected(enc.error());  // propaga a causa (entropia/chave)

    QFile fOut(destino);
    if (!fOut.open(QFile::WriteOnly)) return std::unexpected(ErroCripto::FormatoInvalido);
    fOut.write(*enc);
    fOut.close();

    return {};
}

std::expected<QByteArray, ErroCripto> Criptografia::descriptografarArquivo(const QString& caminho) {
    QFile f(caminho);
    if (!f.open(QFile::ReadOnly)) return std::unexpected(ErroCripto::FormatoInvalido);

    QByteArray enc = f.readAll();
    f.close();

    // ID-180: decifra para bytes puros. NUNCA via descriptografarTexto()->toUtf8() — o
    // resultado passaria por QString (fromUtf8 lossy) e voltaria a bytes, destruindo
    // qualquer payload binário. decifrarBytes preserva o conteúdo octeto-a-octeto.
    return decifrarBytes(enc);  // caller recebe os bytes íntegros; erro tipado propaga
}
