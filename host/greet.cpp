// The client's side of TLS for the Eider core: fetch, WebSocket and bao install (core/greet.ei), by
// AWS-LC's libssl as node:tls (host/tls.cpp), but on the socket itself and from Eider's tasks: any
// thread may call these, and no call waits.
#include "system.h"
#include "native.h"
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace {

// What core/greet.ei knows too.
enum : int64_t { Over = 0, Failed = -1, Readable = -2, Writable = -3 };
enum Fact : int32_t { Protocol = 0, Cipher = 1, Problem = 2 };

struct Greeting {
    std::mutex lock; // one task may read while another writes
    bssl::UniquePtr<SSL> ssl;
    std::string problem;
    bool greeted = false; // the library takes this back when a connection ends badly
};

std::string_view text(const uint8_t* bytes, uint64_t n) { return { reinterpret_cast<const char*>(bytes), n }; }
bssl::UniquePtr<BIO> reader(std::string_view from) { return bssl::UniquePtr<BIO>(BIO_new_mem_buf(from.data(), static_cast<ossl_ssize_t>(from.size()))); }
int noPassphrase(char*, int, int, void*) { return 0; }

std::string libraryProblem(const char* otherwise)
{
    uint32_t error = ERR_get_error();
    ERR_clear_error();
    const char* reason = error ? ERR_reason_error_string(error) : nullptr;
    return reason ? reason : otherwise;
}

// The library's way to the socket. Its own takes the system's number of it, which Eider's is not on Windows.
int socketOf(BIO* bio) { return static_cast<int>(reinterpret_cast<intptr_t>(BIO_get_data(bio))) - 1; }
int readSocket(BIO* bio, char* out, int size)
{
    BIO_clear_retry_flags(bio);
    int64_t n = bao::receiveSome(socketOf(bio), out, static_cast<size_t>(size));
    if (n == bao::kLater)
        BIO_set_retry_read(bio);
    return n < 0 ? -1 : static_cast<int>(n);
}
int writeSocket(BIO* bio, const char* data, int size)
{
    BIO_clear_retry_flags(bio);
    int64_t n = bao::sendSome(socketOf(bio), data, static_cast<size_t>(size));
    if (n == bao::kLater)
        BIO_set_retry_write(bio);
    return n < 0 ? -1 : static_cast<int>(n);
}
long controlSocket(BIO*, int what, long, void*) { return what == BIO_CTRL_FLUSH; }
bool useSocket(SSL* ssl, int socket)
{
    static BIO_METHOD* const way = [] {
        auto* made = BIO_meth_new(BIO_TYPE_SOCKET, "Eider's socket");
        BIO_meth_set_read(made, readSocket);
        BIO_meth_set_write(made, writeSocket);
        BIO_meth_set_ctrl(made, controlSocket);
        return made;
    }();
    BIO* bio = BIO_new(way);
    if (!bio)
        return false;
    BIO_set_data(bio, reinterpret_cast<void*>(static_cast<intptr_t>(socket) + 1));
    BIO_set_init(bio, 1);
    SSL_set_bio(ssl, bio, bio);
    return true;
}

size_t addAuthorities(X509_STORE* to, std::string_view from)
{
    auto bytes = reader(from);
    size_t count = 0;
    while (bssl::UniquePtr<X509> cert { PEM_read_bio_X509_AUX(bytes.get(), nullptr, noPassphrase, nullptr) }) {
        X509_STORE_add_cert(to, cert.get());
        count++;
    }
    ERR_clear_error();
    return count;
}
size_t addSystem(X509_STORE* to)
{
    return addAuthorities(to, bao::systemAuthorities());
}

// A certificate that the program trusts itself is good, also if it may not sign others (as in host/tls.cpp).
int judge(int good, X509_STORE_CTX* check)
{
    int error = X509_STORE_CTX_get_error(check);
    X509* cert = X509_STORE_CTX_get0_cert(check);
    // A server that sends only its own certificate: OpenSSL goes on and ends with this error, which programs look for.
    if (!good && error == X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY && X509_STORE_CTX_get_error_depth(check) == 0)
        X509_STORE_CTX_set_error(check, X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE);
    if (good || !cert || (error != X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT && error != X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY && error != X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE)
        || X509_NAME_cmp(X509_get_subject_name(cert), X509_get_issuer_name(cert)))
        return good;
    auto* objects = X509_STORE_get0_objects(X509_STORE_CTX_get0_store(check));
    for (size_t i = 0; i < sk_X509_OBJECT_num(objects); i++)
        if (auto* one = X509_OBJECT_get0_X509(sk_X509_OBJECT_value(objects, i)); one && X509_cmp(one, cert) == 0) {
            X509_STORE_CTX_set_error(check, X509_V_OK);
            return 1;
        }
    return 0;
}

// `trust` is what trustText in js/http.js makes: nothing for the system's authorities, or "insecure" or nothing,
// authorities in place of the system's, and a certificate and a key of the program's own, with a byte 1 between them.
bssl::UniquePtr<SSL_CTX> make(std::string_view trust, std::string& problem)
{
    std::string_view parts[4];
    for (auto& part : parts) {
        size_t end = std::min(trust.find('\1'), trust.size());
        part = trust.substr(0, end);
        trust.remove_prefix(std::min(end + 1, trust.size()));
    }
    bssl::UniquePtr<SSL_CTX> made(SSL_CTX_new(TLS_client_method()));
    auto* ssl = made.get();
    // Node's list, as far as the library has it.
    if (!ssl || !SSL_CTX_set_min_proto_version(ssl, TLS1_2_VERSION)
        || !SSL_CTX_set_cipher_list(ssl, "ECDHE-RSA-AES128-GCM-SHA256:ECDHE-ECDSA-AES128-GCM-SHA256:ECDHE-RSA-AES256-GCM-SHA384:ECDHE-ECDSA-AES256-GCM-SHA384:ECDHE-RSA-AES128-SHA256:ECDHE-RSA-AES256-SHA384:HIGH:!aNULL:!eNULL:!EXPORT:!DES:!RC4:!MD5:!PSK:!SRP:!CAMELLIA")) {
        problem = libraryProblem("the library does not start");
        return nullptr;
    }
    ERR_clear_error(); // ciphers in the list that the library does not have
    SSL_CTX_set_mode(ssl, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
    SSL_CTX_set_session_cache_mode(ssl, SSL_SESS_CACHE_OFF);
    if (parts[0] == "insecure")
        SSL_CTX_set_verify(ssl, SSL_VERIFY_NONE, nullptr);
    else {
        SSL_CTX_set_verify(ssl, SSL_VERIFY_PEER, judge);
        auto* store = SSL_CTX_get_cert_store(ssl);
        if (!(parts[1].empty() ? addSystem(store) : addAuthorities(store, parts[1]))) {
            problem = parts[1].empty() ? "no system certificate bundle found" : "no certificate in the authorities to trust";
            return nullptr;
        }
    }
    if (!parts[2].empty()) {
        auto from = reader(parts[2]), keys = reader(parts[3]);
        bssl::UniquePtr<X509> leaf(PEM_read_bio_X509_AUX(from.get(), nullptr, noPassphrase, nullptr));
        bssl::UniquePtr<EVP_PKEY> key(PEM_read_bio_PrivateKey(keys.get(), nullptr, noPassphrase, nullptr));
        if (!leaf || !key || !SSL_CTX_use_certificate(ssl, leaf.get()) || !SSL_CTX_use_PrivateKey(ssl, key.get())) {
            problem = libraryProblem("the certificate or key is not valid");
            return nullptr;
        }
        while (bssl::UniquePtr<X509> next { PEM_read_bio_X509(from.get(), nullptr, noPassphrase, nullptr) })
            SSL_CTX_add1_chain_cert(ssl, next.get());
        ERR_clear_error();
    }
    return made;
}

// One for each `trust`, made when first needed, for all threads. A program has few.
SSL_CTX* contextFor(std::string_view trust, std::string& problem)
{
    static std::mutex lock;
    static auto& known = *new std::map<std::string, bssl::UniquePtr<SSL_CTX>, std::less<>>;
    std::lock_guard held(lock);
    auto found = known.find(trust);
    if (found == known.end()) {
        auto made = make(trust, problem);
        if (!made)
            return nullptr;
        found = known.emplace(trust, std::move(made)).first;
    }
    return found->second.get();
}

int64_t outcome(Greeting& g, int result, const char* what)
{
    auto* ssl = g.ssl.get();
    switch (SSL_get_error(ssl, result)) {
    case SSL_ERROR_WANT_READ:
        return Readable;
    case SSL_ERROR_WANT_WRITE:
        return Writable;
    case SSL_ERROR_ZERO_RETURN:
        return Over;
    case SSL_ERROR_SYSCALL: {
        // The other side has gone without a word of its end. Many servers do that, and Node takes it for the end too.
        int why = errno;
        ERR_clear_error();
        if (result == 0 && g.greeted)
            return Over;
        g.problem = result == 0 ? "the server closed the connection during the handshake" : bao::errorText(why);
        return Failed;
    }
    case SSL_ERROR_SSL:
        // The library's other way to say the same.
        if (g.greeted && ERR_GET_LIB(ERR_peek_error()) == ERR_LIB_SSL && ERR_GET_REASON(ERR_peek_error()) == SSL_R_UNEXPECTED_EOF_WHILE_READING) {
            ERR_clear_error();
            return Over;
        }
        break;
    default:
        break;
    }
    if (long bad = SSL_get_verify_result(ssl); bad != X509_V_OK && !g.greeted)
        g.problem = std::string("certificate: ") + X509_verify_cert_error_string(bad);
    else
        g.problem = libraryProblem(what);
    ERR_clear_error();
    return Failed;
}

} // namespace

extern "C" {

// A handshake on a connected socket that does not block, with the server `name` and the protocols on offer, a
// byte 1 between them. It gets its problem, if there is one already, from bao_greet_fact.
Greeting* bao_greet_new(int32_t fd, const uint8_t* trust, uint64_t trustSize, const uint8_t* name, uint64_t nameSize, const uint8_t* protocols, uint64_t protocolsSize)
{
    auto* g = new Greeting;
    auto* context = contextFor(text(trust, trustSize), g->problem);
    if (!context)
        return g;
    bssl::UniquePtr<SSL> ssl(SSL_new(context));
    std::string host(text(name, nameSize));
    if (!ssl || !useSocket(ssl.get(), fd)) {
        g->problem = libraryProblem("the library does not start");
        return g;
    }
    auto* parameters = SSL_get0_param(ssl.get());
    uint8_t address[16];
    bool good;
    if (inet_pton(AF_INET, host.c_str(), address) == 1)
        good = X509_VERIFY_PARAM_set1_ip(parameters, address, 4);
    else if (inet_pton(AF_INET6, host.c_str(), address) == 1)
        good = X509_VERIFY_PARAM_set1_ip(parameters, address, 16);
    else {
        // A name may end in a dot, which certificates and servers do not know.
        if (host.ends_with('.'))
            host.pop_back();
        X509_VERIFY_PARAM_set_hostflags(parameters, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS | X509_CHECK_FLAG_NEVER_CHECK_SUBJECT);
        good = !host.empty() && X509_VERIFY_PARAM_set1_host(parameters, host.data(), host.size()) && SSL_set_tlsext_host_name(ssl.get(), host.c_str());
    }
    if (!good) {
        g->problem = libraryProblem("the host name is not valid");
        return g;
    }
    std::string offer;
    for (auto rest = text(protocols, protocolsSize); !rest.empty();) {
        size_t end = std::min(rest.find('\1'), rest.size());
        offer.push_back(static_cast<char>(end));
        offer.append(rest.substr(0, end));
        rest.remove_prefix(std::min(end + 1, rest.size()));
    }
    if (!offer.empty())
        SSL_set_alpn_protos(ssl.get(), reinterpret_cast<const uint8_t*>(offer.data()), static_cast<unsigned>(offer.size()));
    SSL_set_connect_state(ssl.get());
    // A server may ask a client of TLS 1.2 to shake hands again.
    SSL_set_renegotiate_mode(ssl.get(), ssl_renegotiate_freely);
    g->ssl = std::move(ssl);
    return g;
}
void bao_greet_free(Greeting* g) { delete g; }

// 1 when the handshake is done, or what it waits for, or Failed.
int64_t bao_greet_shake(Greeting* g)
{
    std::lock_guard held(g->lock);
    if (!g->ssl)
        return Failed;
    ERR_clear_error();
    int r = SSL_do_handshake(g->ssl.get());
    g->greeted = r == 1;
    return r == 1 ? 1 : outcome(*g, r, "the handshake failed");
}

// How many bytes it has read, or Over, or what it waits for, or Failed.
int64_t bao_greet_read(Greeting* g, uint8_t* out, uint64_t n)
{
    std::lock_guard held(g->lock);
    ERR_clear_error();
    int r = SSL_read(g->ssl.get(), out, static_cast<int>(std::min<uint64_t>(n, 1 << 30)));
    return r > 0 ? r : outcome(*g, r, "the connection failed");
}

// The same for writing what is after `from`.
int64_t bao_greet_write(Greeting* g, int64_t from, const uint8_t* bytes, uint64_t n)
{
    std::lock_guard held(g->lock);
    ERR_clear_error();
    int r = SSL_write(g->ssl.get(), bytes + from, static_cast<int>(std::min<uint64_t>(n - static_cast<uint64_t>(from), 1 << 30)));
    if (r > 0)
        return r;
    int64_t what = outcome(*g, r, "the connection failed");
    return what == Over ? Failed : what;
}

// Whether something has been read from the socket that was not asked for yet. Of a record that has not come whole the
// socket tells.
bool bao_greet_ready(Greeting* g)
{
    std::lock_guard held(g->lock);
    return SSL_pending(g->ssl.get()) > 0;
}

// Says that this side ends, if the socket takes it at once.
void bao_greet_end(Greeting* g)
{
    std::lock_guard held(g->lock);
    ERR_clear_error();
    SSL_shutdown(g->ssl.get());
    ERR_clear_error();
}

// Puts a fact into `out` and answers its length.
int64_t bao_greet_fact(Greeting* g, int32_t which, uint8_t* out, uint64_t n)
{
    std::lock_guard held(g->lock);
    std::string_view fact;
    if (which == Problem)
        fact = g->problem;
    else if (which == Protocol) {
        const uint8_t* name = nullptr;
        unsigned size = 0;
        SSL_get0_alpn_selected(g->ssl.get(), &name, &size);
        fact = text(name, size);
    } else if (which == Cipher)
        fact = SSL_get_cipher_name(g->ssl.get());
    size_t size = std::min<size_t>(n, fact.size());
    memcpy(out, fact.data(), size);
    return static_cast<int64_t>(size);
}

}
