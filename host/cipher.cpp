// What crypto.subtle and node:crypto need and the toolchain's crypto package does not offer: old
#include <openssl/mem.h>
// or rarely used algorithms. The work is done by the library under that package, AWS-LC, whose
#include <openssl/mem.h>
// headers do not come with the toolchain, so the functions are declared here.
#include <openssl/mem.h>
#include <cstdint>
#include <openssl/mem.h>
#include <cstring>
#include <openssl/mem.h>
#include <memory>
#include <openssl/mem.h>
#include <string>
#include <openssl/mem.h>
#include <string_view>
#include <openssl/mem.h>
#include <unordered_map>
#include <openssl/mem.h>
#include <vector>
#include <openssl/mem.h>

#include <openssl/mem.h>
extern "C" {
#include <openssl/mem.h>
struct evp_cipher_st; struct evp_cipher_ctx_st; struct env_md_st; struct rsa_st; struct bignum_st; struct evp_pkey_st;
#include <openssl/mem.h>
struct evp_pkey_ctx_st; struct evp_md_ctx_st; struct ec_key_st; struct ecdsa_sig_st; struct engine_st; struct ec_group_st; struct ec_point_st; struct aes_key_st;
#include <openssl/mem.h>
struct dsa_st; struct dsa_sig_st; struct pkcs12_st; struct x509_st; struct stack_st;
#include <openssl/mem.h>
const evp_cipher_st* EVP_get_cipherbyname(const char*);
#include <openssl/mem.h>
evp_cipher_ctx_st* EVP_CIPHER_CTX_new();
#include <openssl/mem.h>
void EVP_CIPHER_CTX_free(evp_cipher_ctx_st*);
#include <openssl/mem.h>
int EVP_CipherInit_ex(evp_cipher_ctx_st*, const evp_cipher_st*, engine_st*, const uint8_t* key, const uint8_t* iv, int encrypt);
#include <openssl/mem.h>
int EVP_CipherUpdate(evp_cipher_ctx_st*, uint8_t* out, int* outLength, const uint8_t* in, int inLength);
#include <openssl/mem.h>
int EVP_CipherFinal_ex(evp_cipher_ctx_st*, uint8_t* out, int* outLength);
#include <openssl/mem.h>
int EVP_CIPHER_CTX_ctrl(evp_cipher_ctx_st*, int command, int argument, void*);
#include <openssl/mem.h>
int EVP_CIPHER_CTX_set_padding(evp_cipher_ctx_st*, int);
#include <openssl/mem.h>
unsigned EVP_CIPHER_key_length(const evp_cipher_st*);
#include <openssl/mem.h>
unsigned EVP_CIPHER_iv_length(const evp_cipher_st*);
#include <openssl/mem.h>
const env_md_st* EVP_get_digestbyname(const char*);
#include <openssl/mem.h>
size_t EVP_MD_size(const env_md_st*);
#include <openssl/mem.h>
int EVP_Digest(const void*, size_t, uint8_t*, unsigned*, const env_md_st*, engine_st*);
#include <openssl/mem.h>
uint8_t* HMAC(const env_md_st*, const void* key, size_t, const uint8_t* data, size_t, uint8_t* out, unsigned* outLength);
#include <openssl/mem.h>
int PKCS5_PBKDF2_HMAC(const char*, size_t, const uint8_t* salt, size_t, uint32_t iterations, const env_md_st*, size_t keyLength, uint8_t* out);
#include <openssl/mem.h>
int HKDF(uint8_t* out, size_t, const env_md_st*, const uint8_t* secret, size_t, const uint8_t* salt, size_t, const uint8_t* info, size_t);
#include <openssl/mem.h>
bignum_st* BN_new();
#include <openssl/mem.h>
void BN_free(bignum_st*);
#include <openssl/mem.h>
bignum_st* BN_bin2bn(const uint8_t*, size_t, bignum_st*);
#include <openssl/mem.h>
int BN_bn2bin_padded(uint8_t*, size_t, const bignum_st*);
#include <openssl/mem.h>
rsa_st* RSA_new();
#include <openssl/mem.h>
void RSA_free(rsa_st*);
#include <openssl/mem.h>
int RSA_generate_key_ex(rsa_st*, int bits, const bignum_st* e, void*);
#include <openssl/mem.h>
rsa_st* RSA_public_key_from_bytes(const uint8_t*, size_t);
#include <openssl/mem.h>
rsa_st* RSA_private_key_from_bytes(const uint8_t*, size_t);
#include <openssl/mem.h>
int RSA_private_key_to_bytes(uint8_t**, size_t*, const rsa_st*);
#include <openssl/mem.h>
unsigned RSA_size(const rsa_st*);
#include <openssl/mem.h>
struct hmac_ctx_st;
#include <openssl/mem.h>
hmac_ctx_st* HMAC_CTX_new();
#include <openssl/mem.h>
void HMAC_CTX_free(hmac_ctx_st*);
#include <openssl/mem.h>
int HMAC_Init_ex(hmac_ctx_st*, const void* key, size_t, const env_md_st*, engine_st*);
#include <openssl/mem.h>
int HMAC_Update(hmac_ctx_st*, const uint8_t*, size_t);
#include <openssl/mem.h>
int HMAC_Final(hmac_ctx_st*, uint8_t*, unsigned*);
#include <openssl/mem.h>
int EVP_DigestInit_ex(evp_md_ctx_st*, const env_md_st*, engine_st*);
#include <openssl/mem.h>
int EVP_DigestUpdate(evp_md_ctx_st*, const void*, size_t);
#include <openssl/mem.h>
int EVP_DigestFinal_ex(evp_md_ctx_st*, uint8_t*, unsigned*);
#include <openssl/mem.h>
int EVP_DigestFinalXOF(evp_md_ctx_st*, uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_MD_CTX_copy_ex(evp_md_ctx_st*, const evp_md_ctx_st*);
#include <openssl/mem.h>
uint32_t EVP_MD_flags(const env_md_st*);
#include <openssl/mem.h>
uint32_t EVP_CIPHER_mode(const evp_cipher_st*);
#include <openssl/mem.h>
unsigned EVP_CIPHER_block_size(const evp_cipher_st*);
#include <openssl/mem.h>
int EVP_CIPHER_nid(const evp_cipher_st*);
#include <openssl/mem.h>
int RSA_private_encrypt(size_t, const uint8_t* from, uint8_t* to, rsa_st*, int padding);
#include <openssl/mem.h>
int RSA_public_decrypt(size_t, const uint8_t* from, uint8_t* to, rsa_st*, int padding);
#include <openssl/mem.h>
struct bignum_ctx;
#include <openssl/mem.h>
bignum_ctx* BN_CTX_new();
#include <openssl/mem.h>
void BN_CTX_free(bignum_ctx*);
#include <openssl/mem.h>
int BN_mod_exp(bignum_st*, const bignum_st* base, const bignum_st* exponent, const bignum_st* modulus, bignum_ctx*);
#include <openssl/mem.h>
unsigned BN_num_bytes(const bignum_st*);
#include <openssl/mem.h>
int BN_is_zero(const bignum_st*);
#include <openssl/mem.h>
int BN_generate_prime_ex(bignum_st*, int bits, int safe, const bignum_st* add, const bignum_st* rem, void*);
#include <openssl/mem.h>
int BN_is_prime_ex(const bignum_st*, int checks, bignum_ctx*, void*);
#include <openssl/mem.h>
bignum_st* BN_copy(bignum_st*, const bignum_st*);
#include <openssl/mem.h>
int BN_rand(bignum_st*, int bits, int top, int bottom);
#include <openssl/mem.h>
uint64_t BN_mod_word(const bignum_st*, uint64_t);
#include <openssl/mem.h>
int BN_add_word(bignum_st*, uint64_t);
#include <openssl/mem.h>
int BN_sub_word(bignum_st*, uint64_t);
#include <openssl/mem.h>
int BN_rshift1(bignum_st*, const bignum_st*);
#include <openssl/mem.h>
int BN_is_one(const bignum_st*);
#include <openssl/mem.h>
int BN_set_word(bignum_st*, uint64_t);
#include <openssl/mem.h>
unsigned BN_num_bits(const bignum_st*);
#include <openssl/mem.h>
void OPENSSL_free(void*);
#include <openssl/mem.h>
void* OPENSSL_memdup(const void*, size_t);
#include <openssl/mem.h>
evp_pkey_st* EVP_PKEY_new();
#include <openssl/mem.h>
void EVP_PKEY_free(evp_pkey_st*);
#include <openssl/mem.h>
int EVP_PKEY_set1_RSA(evp_pkey_st*, rsa_st*);
#include <openssl/mem.h>
evp_pkey_ctx_st* EVP_PKEY_CTX_new(evp_pkey_st*, engine_st*);
#include <openssl/mem.h>
void EVP_PKEY_CTX_free(evp_pkey_ctx_st*);
#include <openssl/mem.h>
int EVP_PKEY_encrypt_init(evp_pkey_ctx_st*);
#include <openssl/mem.h>
int EVP_PKEY_encrypt(evp_pkey_ctx_st*, uint8_t*, size_t*, const uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_PKEY_decrypt_init(evp_pkey_ctx_st*);
#include <openssl/mem.h>
int EVP_PKEY_decrypt(evp_pkey_ctx_st*, uint8_t*, size_t*, const uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_rsa_padding(evp_pkey_ctx_st*, int);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_rsa_oaep_md(evp_pkey_ctx_st*, const env_md_st*);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_rsa_mgf1_md(evp_pkey_ctx_st*, const env_md_st*);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set0_rsa_oaep_label(evp_pkey_ctx_st*, uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_rsa_pss_saltlen(evp_pkey_ctx_st*, int);
#include <openssl/mem.h>
evp_md_ctx_st* EVP_MD_CTX_new();
#include <openssl/mem.h>
void EVP_MD_CTX_free(evp_md_ctx_st*);
#include <openssl/mem.h>
int EVP_DigestSignInit(evp_md_ctx_st*, evp_pkey_ctx_st**, const env_md_st*, engine_st*, evp_pkey_st*);
#include <openssl/mem.h>
int EVP_DigestSign(evp_md_ctx_st*, uint8_t*, size_t*, const uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_DigestVerifyInit(evp_md_ctx_st*, evp_pkey_ctx_st**, const env_md_st*, engine_st*, evp_pkey_st*);
#include <openssl/mem.h>
int EVP_DigestVerify(evp_md_ctx_st*, const uint8_t* signature, size_t, const uint8_t*, size_t);
#include <openssl/mem.h>
ec_key_st* EC_KEY_new_by_curve_name(int);
#include <openssl/mem.h>
void EC_KEY_free(ec_key_st*);
#include <openssl/mem.h>
int EC_KEY_generate_key(ec_key_st*);
#include <openssl/mem.h>
int EC_KEY_set_private_key(ec_key_st*, const bignum_st*);
#include <openssl/mem.h>
int EC_POINT_oct2point(const ec_group_st*, ec_point_st*, const uint8_t*, size_t, void*);
#include <openssl/mem.h>
int EC_KEY_check_key(const ec_key_st*);
#include <openssl/mem.h>
const ec_group_st* EC_KEY_get0_group(const ec_key_st*);
#include <openssl/mem.h>
const ec_point_st* EC_KEY_get0_public_key(const ec_key_st*);
#include <openssl/mem.h>
const bignum_st* EC_KEY_get0_private_key(const ec_key_st*);
#include <openssl/mem.h>
int EC_KEY_set_public_key(ec_key_st*, const ec_point_st*);
#include <openssl/mem.h>
ec_point_st* EC_POINT_new(const ec_group_st*);
#include <openssl/mem.h>
void EC_POINT_free(ec_point_st*);
#include <openssl/mem.h>
int EC_POINT_mul(const ec_group_st*, ec_point_st*, const bignum_st* n, const ec_point_st* q, const bignum_st* m, void*);
#include <openssl/mem.h>
size_t EC_POINT_point2oct(const ec_group_st*, const ec_point_st*, int form, uint8_t*, size_t, void*);
#include <openssl/mem.h>
int ECDH_compute_key(void* out, size_t, const ec_point_st*, const ec_key_st*, void* kdf);
#include <openssl/mem.h>
ecdsa_sig_st* ECDSA_do_sign(const uint8_t* digest, size_t, const ec_key_st*);
#include <openssl/mem.h>
int ECDSA_do_verify(const uint8_t* digest, size_t, const ecdsa_sig_st*, const ec_key_st*);
#include <openssl/mem.h>
ecdsa_sig_st* ECDSA_SIG_new();
#include <openssl/mem.h>
void ECDSA_SIG_free(ecdsa_sig_st*);
#include <openssl/mem.h>
void ECDSA_SIG_get0(const ecdsa_sig_st*, const bignum_st** r, const bignum_st** s);
#include <openssl/mem.h>
int ECDSA_SIG_set0(ecdsa_sig_st*, bignum_st* r, bignum_st* s);
#include <openssl/mem.h>
void ERR_clear_error();
#include <openssl/mem.h>
void AES_decrypt(const uint8_t* in, uint8_t* out, const aes_key_st*);
#include <openssl/mem.h>
void AES_encrypt(const uint8_t* in, uint8_t* out, const aes_key_st*);
#include <openssl/mem.h>
int AES_set_encrypt_key(const uint8_t*, unsigned bits, aes_key_st*);
#include <openssl/mem.h>
int AES_set_decrypt_key(const uint8_t*, unsigned bits, aes_key_st*);
#include <openssl/mem.h>
struct evp_aead_st; struct evp_aead_ctx_st;
#include <openssl/mem.h>
const evp_aead_st* EVP_aead_chacha20_poly1305();
#include <openssl/mem.h>
evp_aead_ctx_st* EVP_AEAD_CTX_new(const evp_aead_st*, const uint8_t* key, size_t, size_t tagLength);
#include <openssl/mem.h>
void EVP_AEAD_CTX_free(evp_aead_ctx_st*);
#include <openssl/mem.h>
int EVP_AEAD_CTX_seal(const evp_aead_ctx_st*, uint8_t* out, size_t* outLength, size_t most, const uint8_t* nonce, size_t, const uint8_t* in, size_t, const uint8_t* extra, size_t);
#include <openssl/mem.h>
int EVP_AEAD_CTX_open(const evp_aead_ctx_st*, uint8_t* out, size_t* outLength, size_t most, const uint8_t* nonce, size_t, const uint8_t* in, size_t, const uint8_t* extra, size_t);
#include <openssl/mem.h>
int ml_dsa_44_keypair_internal(uint8_t* open, uint8_t* secret, const uint8_t* seed);
#include <openssl/mem.h>
int ml_dsa_65_keypair_internal(uint8_t* open, uint8_t* secret, const uint8_t* seed);
#include <openssl/mem.h>
int ml_dsa_87_keypair_internal(uint8_t* open, uint8_t* secret, const uint8_t* seed);
#include <openssl/mem.h>
int ml_dsa_44_sign(const uint8_t* secret, uint8_t* signature, size_t*, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int ml_dsa_65_sign(const uint8_t* secret, uint8_t* signature, size_t*, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int ml_dsa_87_sign(const uint8_t* secret, uint8_t* signature, size_t*, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int ml_dsa_44_verify(const uint8_t* open, const uint8_t* signature, size_t, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int ml_dsa_65_verify(const uint8_t* open, const uint8_t* signature, size_t, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int ml_dsa_87_verify(const uint8_t* open, const uint8_t* signature, size_t, const uint8_t*, size_t, const uint8_t* context, size_t);
#include <openssl/mem.h>
int OBJ_sn2nid(const char*);
#include <openssl/mem.h>
evp_pkey_ctx_st* EVP_PKEY_CTX_new_id(int, engine_st*);
#include <openssl/mem.h>
int EVP_PKEY_CTX_kem_set_params(evp_pkey_ctx_st*, int);
#include <openssl/mem.h>
int EVP_PKEY_keygen_init(evp_pkey_ctx_st*);
#include <openssl/mem.h>
int EVP_PKEY_keygen_deterministic(evp_pkey_ctx_st*, evp_pkey_st**, const uint8_t* seed, size_t*);
#include <openssl/mem.h>
int EVP_PKEY_get_raw_public_key(const evp_pkey_st*, uint8_t*, size_t*);
#include <openssl/mem.h>
evp_pkey_st* EVP_PKEY_kem_new_raw_public_key(int, const uint8_t*, size_t);
#include <openssl/mem.h>
int EVP_PKEY_encapsulate(evp_pkey_ctx_st*, uint8_t* text, size_t*, uint8_t* secret, size_t*);
#include <openssl/mem.h>
int EVP_PKEY_decapsulate(evp_pkey_ctx_st*, uint8_t* secret, size_t*, const uint8_t* text, size_t);
#include <openssl/mem.h>
dsa_st* DSA_new();
#include <openssl/mem.h>
int BN_gcd(bignum_st*, const bignum_st*, const bignum_st*, bignum_ctx*);
#include <openssl/mem.h>
int BN_nnmod(bignum_st*, const bignum_st*, const bignum_st*, bignum_ctx*);
#include <openssl/mem.h>
int BN_sub(bignum_st*, const bignum_st*, const bignum_st*);
#include <openssl/mem.h>
int BN_add(bignum_st*, const bignum_st*, const bignum_st*);
#include <openssl/mem.h>
int BN_is_odd(const bignum_st*);
#include <openssl/mem.h>
void DSA_free(dsa_st*);
#include <openssl/mem.h>
int DSA_set0_pqg(dsa_st*, bignum_st* p, bignum_st* q, bignum_st* g);
#include <openssl/mem.h>
int DSA_set0_key(dsa_st*, bignum_st* open, bignum_st* secret);
#include <openssl/mem.h>
void DSA_get0_pqg(const dsa_st*, const bignum_st** p, const bignum_st** q, const bignum_st** g);
#include <openssl/mem.h>
void DSA_get0_key(const dsa_st*, const bignum_st** open, const bignum_st** secret);
#include <openssl/mem.h>
int DSA_generate_key(dsa_st*);
#include <openssl/mem.h>
dsa_sig_st* DSA_do_sign(const uint8_t* digest, size_t, const dsa_st*);
#include <openssl/mem.h>
int DSA_do_verify(const uint8_t* digest, size_t, const dsa_sig_st*, const dsa_st*);
#include <openssl/mem.h>
dsa_sig_st* DSA_SIG_new();
#include <openssl/mem.h>
void DSA_SIG_free(dsa_sig_st*);
#include <openssl/mem.h>
void DSA_SIG_get0(const dsa_sig_st*, const bignum_st** r, const bignum_st** s);
#include <openssl/mem.h>
int DSA_SIG_set0(dsa_sig_st*, bignum_st* r, bignum_st* s);
#include <openssl/mem.h>
evp_pkey_ctx_st* EVP_PKEY_CTX_new_id(int, engine_st*);
#include <openssl/mem.h>
int EVP_PKEY_paramgen_init(evp_pkey_ctx_st*);
#include <openssl/mem.h>
int EVP_PKEY_paramgen(evp_pkey_ctx_st*, evp_pkey_st**);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_dsa_paramgen_bits(evp_pkey_ctx_st*, int);
#include <openssl/mem.h>
int EVP_PKEY_CTX_set_dsa_paramgen_q_bits(evp_pkey_ctx_st*, int);
#include <openssl/mem.h>
dsa_st* EVP_PKEY_get0_DSA(const evp_pkey_st*);
#include <openssl/mem.h>
pkcs12_st* d2i_PKCS12(pkcs12_st**, const uint8_t**, size_t);
#include <openssl/mem.h>
void PKCS12_free(pkcs12_st*);
#include <openssl/mem.h>
int PKCS12_verify_mac(const pkcs12_st*, const char*, int);
#include <openssl/mem.h>
int PKCS12_parse(const pkcs12_st*, const char*, evp_pkey_st**, x509_st**, stack_st**);
#include <openssl/mem.h>
void X509_free(x509_st*);
#include <openssl/mem.h>
int i2d_X509(x509_st*, uint8_t**);
#include <openssl/mem.h>
size_t OPENSSL_sk_num(const stack_st*);
#include <openssl/mem.h>
void* OPENSSL_sk_value(const stack_st*, size_t);
#include <openssl/mem.h>
void OPENSSL_sk_free(stack_st*);
#include <openssl/mem.h>
void CBB_zero(void*);
#include <openssl/mem.h>
int CBB_init(void*, size_t);
#include <openssl/mem.h>
int CBB_finish(void*, uint8_t**, size_t*);
#include <openssl/mem.h>
void CBB_cleanup(void*);
#include <openssl/mem.h>
int EVP_marshal_private_key(void*, const evp_pkey_st*);
#include <openssl/mem.h>
int AES_wrap_key(const aes_key_st*, const uint8_t* iv, uint8_t* out, const uint8_t* in, size_t);
#include <openssl/mem.h>
int AES_unwrap_key(const aes_key_st*, const uint8_t* iv, uint8_t* out, const uint8_t* in, size_t);
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
namespace bao {
#include <openssl/mem.h>

#include <openssl/mem.h>
template<auto free> struct Free {
#include <openssl/mem.h>
    template<typename T> void operator()(T* p) const { free(p); }
#include <openssl/mem.h>
};
#include <openssl/mem.h>
template<typename T, auto free> using Owned = std::unique_ptr<T, Free<free>>;
#include <openssl/mem.h>
using Pkey = Owned<evp_pkey_st, EVP_PKEY_free>;
#include <openssl/mem.h>
using EcKey = Owned<ec_key_st, EC_KEY_free>;
#include <openssl/mem.h>

#include <openssl/mem.h>
static const uint8_t* data(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }
#include <openssl/mem.h>
static uint8_t* data(std::string& s) { return reinterpret_cast<uint8_t*>(s.data()); }
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool cipher(const std::string& name, bool encrypt, bool padding, const std::string& key, const std::string& iv, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    const evp_cipher_st* kind = EVP_get_cipherbyname(name.c_str());
#include <openssl/mem.h>
    if (!kind || EVP_CIPHER_key_length(kind) != key.size() || EVP_CIPHER_iv_length(kind) != iv.size())
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    Owned<evp_cipher_ctx_st, EVP_CIPHER_CTX_free> context(EVP_CIPHER_CTX_new());
#include <openssl/mem.h>
    if (!EVP_CipherInit_ex(context.get(), kind, nullptr, data(key), data(iv), encrypt) || !EVP_CIPHER_CTX_set_padding(context.get(), padding))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(in.size() + 32);
#include <openssl/mem.h>
    int first = 0, last = 0;
#include <openssl/mem.h>
    if (in.size() > INT32_MAX - 64 || !EVP_CipherUpdate(context.get(), data(out), &first, data(in), static_cast<int>(in.size())) || !EVP_CipherFinal_ex(context.get(), data(out) + first, &last))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(static_cast<size_t>(first + last));
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// Only the last `bits` of the counter count; EVP counts with all 128.
#include <openssl/mem.h>
static bool counter(const std::string& key, std::string iv, unsigned bits, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    std::string name = "aes-" + std::to_string(key.size() * 8) + "-ctr";
#include <openssl/mem.h>
    if (iv.size() != 16 || !bits || bits > 128)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    // How many blocks there are before those bits wrap around.
#include <openssl/mem.h>
    uint64_t blocks = (in.size() + 15) / 16, before = UINT64_MAX;
#include <openssl/mem.h>
    if (bits < 64) {
#include <openssl/mem.h>
        uint64_t low = 0;
#include <openssl/mem.h>
        for (int i = 8; i < 16; i++)
#include <openssl/mem.h>
            low = low << 8 | static_cast<uint8_t>(iv[static_cast<size_t>(i)]);
#include <openssl/mem.h>
        uint64_t mask = (uint64_t(1) << bits) - 1;
#include <openssl/mem.h>
        if (blocks > mask + 1)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        before = mask + 1 - (low & mask);
#include <openssl/mem.h>
    } else if (bits < 128) {
#include <openssl/mem.h>
        uint64_t low = 0;
#include <openssl/mem.h>
        for (int i = 8; i < 16; i++)
#include <openssl/mem.h>
            low = low << 8 | static_cast<uint8_t>(iv[static_cast<size_t>(i)]);
#include <openssl/mem.h>
        bool ones = true; // in the counter's bits above the lowest 64
#include <openssl/mem.h>
        for (unsigned bit = 64; bit < bits; bit++)
#include <openssl/mem.h>
            ones = ones && (static_cast<uint8_t>(iv[15 - bit / 8]) >> (bit % 8) & 1);
#include <openssl/mem.h>
        if (ones && low)
#include <openssl/mem.h>
            before = 0 - low;
#include <openssl/mem.h>
        else if (ones)
#include <openssl/mem.h>
            before = UINT64_MAX;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (blocks <= before)
#include <openssl/mem.h>
        return cipher(name, true, false, key, iv, in, out);
#include <openssl/mem.h>
    std::string rest;
#include <openssl/mem.h>
    if (!cipher(name, true, false, key, iv, in.substr(0, before * 16), out))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    for (unsigned bit = 0; bit < bits; bit++)
#include <openssl/mem.h>
        iv[15 - bit / 8] = static_cast<char>(iv[15 - bit / 8] & ~(1 << (bit % 8)));
#include <openssl/mem.h>
    if (!cipher(name, true, false, key, iv, in.substr(before * 16), rest))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out += rest;
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool gcm(bool encrypt, size_t tag, const std::string& key, const std::string& iv, const std::string& extra, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    const evp_cipher_st* kind = EVP_get_cipherbyname(("aes-" + std::to_string(key.size() * 8) + "-gcm").c_str());
#include <openssl/mem.h>
    if (!kind || iv.empty() || tag > 16 || (!encrypt && in.size() < tag) || in.size() > INT32_MAX - 64 || extra.size() > INT32_MAX)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    Owned<evp_cipher_ctx_st, EVP_CIPHER_CTX_free> context(EVP_CIPHER_CTX_new());
#include <openssl/mem.h>
    auto* c = context.get();
#include <openssl/mem.h>
    size_t n = encrypt ? in.size() : in.size() - tag;
#include <openssl/mem.h>
    int size = 0;
#include <openssl/mem.h>
    if (!EVP_CipherInit_ex(c, kind, nullptr, nullptr, nullptr, encrypt) || !EVP_CIPHER_CTX_ctrl(c, 0x9, static_cast<int>(iv.size()), nullptr)
#include <openssl/mem.h>
        || !EVP_CipherInit_ex(c, nullptr, nullptr, data(key), data(iv), encrypt))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (!encrypt && !EVP_CIPHER_CTX_ctrl(c, 0x11, static_cast<int>(tag), const_cast<char*>(in.data() + n)))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (!extra.empty() && !EVP_CipherUpdate(c, nullptr, &size, data(extra), static_cast<int>(extra.size())))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(n + tag);
#include <openssl/mem.h>
    if (n && !EVP_CipherUpdate(c, data(out), &size, data(in), static_cast<int>(n)))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    uint8_t none[16];
#include <openssl/mem.h>
    if (!EVP_CipherFinal_ex(c, none, &size))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(encrypt ? n + tag : n);
#include <openssl/mem.h>
    return !encrypt || EVP_CIPHER_CTX_ctrl(c, 0x10, static_cast<int>(tag), out.data() + n);
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool wrap(bool encrypt, const std::string& key, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    alignas(16) uint8_t schedule[512]; // an AES_KEY is less than half of this
#include <openssl/mem.h>
    auto* aes = reinterpret_cast<aes_key_st*>(schedule);
#include <openssl/mem.h>
    unsigned bits = static_cast<unsigned>(key.size() * 8);
#include <openssl/mem.h>
    if (encrypt ? AES_set_encrypt_key(data(key), bits, aes) : AES_set_decrypt_key(data(key), bits, aes))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(in.size() + 8);
#include <openssl/mem.h>
    int n = encrypt ? AES_wrap_key(aes, nullptr, data(out), data(in), in.size()) : AES_unwrap_key(aes, nullptr, data(out), data(in), in.size());
#include <openssl/mem.h>
    OPENSSL_cleanse(schedule, sizeof schedule);
#include <openssl/mem.h>
    if (n < 0)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(static_cast<size_t>(n));
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static Pkey rsaKey(const std::string& der, bool secret)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    Owned<rsa_st, RSA_free> rsa(secret ? RSA_private_key_from_bytes(data(der), der.size()) : RSA_public_key_from_bytes(data(der), der.size()));
#include <openssl/mem.h>
    Pkey key;
#include <openssl/mem.h>
    if (rsa) {
#include <openssl/mem.h>
        key.reset(EVP_PKEY_new());
#include <openssl/mem.h>
        if (!EVP_PKEY_set1_RSA(key.get(), rsa.get()))
#include <openssl/mem.h>
            key.reset();
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    return key;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool rsaCrypt(bool encrypt, const env_md_st* md, const env_md_st* mask, int padding, const std::string& der, const std::string& in, const std::string& label, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    Pkey key = rsaKey(der, !encrypt);
#include <openssl/mem.h>
    if (!key)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    Owned<evp_pkey_ctx_st, EVP_PKEY_CTX_free> context(EVP_PKEY_CTX_new(key.get(), nullptr));
#include <openssl/mem.h>
    auto* c = context.get();
#include <openssl/mem.h>
    if ((encrypt ? EVP_PKEY_encrypt_init(c) : EVP_PKEY_decrypt_init(c)) <= 0 || EVP_PKEY_CTX_set_rsa_padding(c, padding) <= 0)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (padding == 4) {
#include <openssl/mem.h>
        if (EVP_PKEY_CTX_set_rsa_oaep_md(c, md) <= 0 || EVP_PKEY_CTX_set_rsa_mgf1_md(c, mask ? mask : md) <= 0)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        if (!label.empty() && EVP_PKEY_CTX_set0_rsa_oaep_label(c, static_cast<uint8_t*>(OPENSSL_memdup(label.data(), label.size())), label.size()) <= 0)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    size_t n = 0;
#include <openssl/mem.h>
    auto run = encrypt ? EVP_PKEY_encrypt : EVP_PKEY_decrypt;
#include <openssl/mem.h>
    if (run(c, nullptr, &n, data(in), in.size()) <= 0)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(n);
#include <openssl/mem.h>
    if (run(c, data(out), &n, data(in), in.size()) <= 0)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(n);
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// `salt` is -1 for PKCS #1 v1.5, and -2 for the longest one, or whichever a signature has.
#include <openssl/mem.h>
static int rsaSignature(bool sign, const env_md_st* md, const env_md_st* mask, int salt, const std::string& der, const std::string& message, const std::string& signature, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    Pkey key = rsaKey(der, sign);
#include <openssl/mem.h>
    if (!key)
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    Owned<evp_md_ctx_st, EVP_MD_CTX_free> context(EVP_MD_CTX_new());
#include <openssl/mem.h>
    evp_pkey_ctx_st* c = nullptr;
#include <openssl/mem.h>
    if ((sign ? EVP_DigestSignInit(context.get(), &c, md, nullptr, key.get()) : EVP_DigestVerifyInit(context.get(), &c, md, nullptr, key.get())) <= 0)
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    if (salt != -1 && (EVP_PKEY_CTX_set_rsa_padding(c, 6) <= 0 || EVP_PKEY_CTX_set_rsa_pss_saltlen(c, salt) <= 0 || (mask && EVP_PKEY_CTX_set_rsa_mgf1_md(c, mask) <= 0)))
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    if (!sign)
#include <openssl/mem.h>
        return EVP_DigestVerify(context.get(), data(signature), signature.size(), data(message), message.size()) == 1;
#include <openssl/mem.h>
    size_t n = 0;
#include <openssl/mem.h>
    if (EVP_DigestSign(context.get(), nullptr, &n, data(message), message.size()) <= 0)
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    out.resize(n);
#include <openssl/mem.h>
    if (EVP_DigestSign(context.get(), data(out), &n, data(message), message.size()) <= 0)
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    out.resize(n);
#include <openssl/mem.h>
    return 1;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static EcKey ecKey(int curve, const std::string* secret, const std::string* point)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    EcKey key(EC_KEY_new_by_curve_name(curve));
#include <openssl/mem.h>
    if (key && secret) {
#include <openssl/mem.h>
        const ec_group_st* group = EC_KEY_get0_group(key.get());
#include <openssl/mem.h>
        Owned<ec_point_st, EC_POINT_free> own(EC_POINT_new(group));
#include <openssl/mem.h>
        Owned<bignum_st, BN_free> number(BN_bin2bn(data(*secret), secret->size(), nullptr));
#include <openssl/mem.h>
        if (!EC_KEY_set_private_key(key.get(), number.get()) || !EC_POINT_mul(group, own.get(), EC_KEY_get0_private_key(key.get()), nullptr, nullptr, nullptr)
#include <openssl/mem.h>
            || !EC_KEY_set_public_key(key.get(), own.get()))
#include <openssl/mem.h>
            key.reset();
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (key && point) {
#include <openssl/mem.h>
        const ec_group_st* group = EC_KEY_get0_group(key.get());
#include <openssl/mem.h>
        Owned<ec_point_st, EC_POINT_free> own(EC_POINT_new(group));
#include <openssl/mem.h>
        if (!EC_POINT_oct2point(group, own.get(), data(*point), point->size(), nullptr) || !EC_KEY_set_public_key(key.get(), own.get()) || !EC_KEY_check_key(key.get()))
#include <openssl/mem.h>
            key.reset();
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    return key;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// ---- A hash, an HMAC or a cipher that gets its input piece by piece. JavaScript has its number,
#include <openssl/mem.h>
// and frees it when the object goes away (js/node/crypto.js).
#include <openssl/mem.h>
struct Stream {
#include <openssl/mem.h>
    const env_md_st* md = nullptr;
#include <openssl/mem.h>
    size_t length = 0; // of the hash, or of the tag
#include <openssl/mem.h>
    Owned<evp_md_ctx_st, EVP_MD_CTX_free> hash;
#include <openssl/mem.h>
    Owned<hmac_ctx_st, HMAC_CTX_free> mac;
#include <openssl/mem.h>
    Owned<evp_cipher_ctx_st, EVP_CIPHER_CTX_free> cipher;
#include <openssl/mem.h>
    bool encrypts = false, sealed = false;
#include <openssl/mem.h>
};
#include <openssl/mem.h>
static thread_local std::unordered_map<int, Stream> streams;
#include <openssl/mem.h>
static thread_local int lastStream = 0;
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool startCipher(Stream& s, const std::string& name, const std::string& key, const std::string& iv)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    const evp_cipher_st* kind = EVP_get_cipherbyname(name.c_str());
#include <openssl/mem.h>
    if (!kind)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    s.cipher.reset(EVP_CIPHER_CTX_new());
#include <openssl/mem.h>
    auto* c = s.cipher.get();
#include <openssl/mem.h>
    s.sealed = s.length > 0;
#include <openssl/mem.h>
    if (!EVP_CipherInit_ex(c, kind, nullptr, nullptr, nullptr, s.encrypts))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (EVP_CIPHER_key_length(kind) != key.size() || (s.sealed ? iv.empty() || !EVP_CIPHER_CTX_ctrl(c, 0x9, static_cast<int>(iv.size()), nullptr) : EVP_CIPHER_iv_length(kind) != iv.size()))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    return EVP_CipherInit_ex(c, nullptr, nullptr, data(key), data(iv), s.encrypts);
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool streamCall(const std::string& op, const std::string& name, int first, int second, const std::vector<std::string>& a, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    if (op == "@s-hash" || op == "@s-mac" || op == "@s-cipher") {
#include <openssl/mem.h>
        Stream s;
#include <openssl/mem.h>
        s.md = EVP_get_digestbyname(name.c_str());
#include <openssl/mem.h>
        if (op == "@s-cipher") {
#include <openssl/mem.h>
            s.encrypts = first;
#include <openssl/mem.h>
            s.length = static_cast<size_t>(second);
#include <openssl/mem.h>
            if (!startCipher(s, name, a[0], a[1]))
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
        } else if (!s.md)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        else if (op == "@s-mac") {
#include <openssl/mem.h>
            s.length = EVP_MD_size(s.md);
#include <openssl/mem.h>
            s.mac.reset(HMAC_CTX_new());
#include <openssl/mem.h>
            if (!HMAC_Init_ex(s.mac.get(), a[0].data(), a[0].size(), s.md, nullptr))
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
        } else {
#include <openssl/mem.h>
            s.length = first < 0 ? EVP_MD_size(s.md) : static_cast<size_t>(first);
#include <openssl/mem.h>
            if (s.length != EVP_MD_size(s.md) && !(EVP_MD_flags(s.md) & 4)) // EVP_MD_FLAG_XOF
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
            s.hash.reset(EVP_MD_CTX_new());
#include <openssl/mem.h>
            if (!EVP_DigestInit_ex(s.hash.get(), s.md, nullptr))
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        streams[++lastStream] = std::move(s);
#include <openssl/mem.h>
        out = std::to_string(lastStream);
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    auto at = streams.find(atoi(name.c_str()));
#include <openssl/mem.h>
    if (at == streams.end())
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    Stream& s = at->second;
#include <openssl/mem.h>
    const std::string& in = a[0];
#include <openssl/mem.h>
    if (op == "@s-free") {
#include <openssl/mem.h>
        streams.erase(at);
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@s-copy") {
#include <openssl/mem.h>
        Stream other;
#include <openssl/mem.h>
        other.md = s.md;
#include <openssl/mem.h>
        other.length = first < 0 ? s.length : static_cast<size_t>(first);
#include <openssl/mem.h>
        other.hash.reset(EVP_MD_CTX_new());
#include <openssl/mem.h>
        if (!s.hash || !EVP_MD_CTX_copy_ex(other.hash.get(), s.hash.get()))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        streams[++lastStream] = std::move(other); // `s` is not valid from here on
#include <openssl/mem.h>
        out = std::to_string(lastStream);
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@s-add") {
#include <openssl/mem.h>
        if (s.hash)
#include <openssl/mem.h>
            return EVP_DigestUpdate(s.hash.get(), in.data(), in.size());
#include <openssl/mem.h>
        if (s.mac)
#include <openssl/mem.h>
            return HMAC_Update(s.mac.get(), data(in), in.size());
#include <openssl/mem.h>
        if (in.size() > INT32_MAX - 64)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        out.resize(in.size() + 32);
#include <openssl/mem.h>
        int n = 0;
#include <openssl/mem.h>
        if (!EVP_CipherUpdate(s.cipher.get(), data(out), &n, data(in), static_cast<int>(in.size())))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        out.resize(static_cast<size_t>(n));
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@s-end") {
#include <openssl/mem.h>
        unsigned n = 0;
#include <openssl/mem.h>
        out.resize(s.cipher ? 32 : std::max<size_t>(s.length, 64));
#include <openssl/mem.h>
        if (s.hash) {
#include <openssl/mem.h>
            bool ok = EVP_MD_flags(s.md) & 4 ? EVP_DigestFinalXOF(s.hash.get(), data(out), s.length) : EVP_DigestFinal_ex(s.hash.get(), data(out), &n);
#include <openssl/mem.h>
            out.resize(s.length);
#include <openssl/mem.h>
            return ok;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        if (s.mac) {
#include <openssl/mem.h>
            bool ok = HMAC_Final(s.mac.get(), data(out), &n);
#include <openssl/mem.h>
            out.resize(n);
#include <openssl/mem.h>
            return ok;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        int last = 0;
#include <openssl/mem.h>
        if (!EVP_CipherFinal_ex(s.cipher.get(), data(out), &last))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        out.resize(static_cast<size_t>(last));
#include <openssl/mem.h>
        if (s.sealed && s.encrypts) { // the tag comes after what is left
#include <openssl/mem.h>
            out.resize(static_cast<size_t>(last) + 16);
#include <openssl/mem.h>
            if (!EVP_CIPHER_CTX_ctrl(s.cipher.get(), 0x10, static_cast<int>(s.length), out.data() + last))
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
            out.resize(static_cast<size_t>(last) + s.length);
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (!s.cipher)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (op == "@s-extra") {
#include <openssl/mem.h>
        int n = 0;
#include <openssl/mem.h>
        return s.sealed && in.size() <= INT32_MAX && EVP_CipherUpdate(s.cipher.get(), nullptr, &n, data(in), static_cast<int>(in.size()));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@s-tag")
#include <openssl/mem.h>
        return s.sealed && !s.encrypts && EVP_CIPHER_CTX_ctrl(s.cipher.get(), 0x11, static_cast<int>(in.size()), const_cast<char*>(in.data()));
#include <openssl/mem.h>
    if (op == "@s-padding")
#include <openssl/mem.h>
        return EVP_CIPHER_CTX_set_padding(s.cipher.get(), first);
#include <openssl/mem.h>
    return false;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
using Number = Owned<bignum_st, BN_free>;
#include <openssl/mem.h>
static Number numberOf(const std::string& bytes) { return Number(BN_bin2bn(data(bytes), bytes.size(), nullptr)); }
#include <openssl/mem.h>
static bool answerNumber(const bignum_st* n, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    out.resize(BN_num_bytes(n));
#include <openssl/mem.h>
    return BN_bn2bin_padded(data(out), out.size(), n);
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// A prime p for which q = (p - 1) / 2 is one too, and p % step == rest. The library looks for q
#include <openssl/mem.h>
// and then tries p, which takes minutes; here a sieve drops what has a small factor in either.
#include <openssl/mem.h>
static bool safePrime(bignum_st* p, int bits, uint64_t step, uint64_t rest)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    static const std::vector<uint32_t> small = [] {
#include <openssl/mem.h>
        std::vector<uint32_t> out;
#include <openssl/mem.h>
        std::vector<bool> crossed(65536);
#include <openssl/mem.h>
        for (uint32_t i = 3; i < crossed.size(); i += 2) {
#include <openssl/mem.h>
            if (crossed[i])
#include <openssl/mem.h>
                continue;
#include <openssl/mem.h>
            out.push_back(i);
#include <openssl/mem.h>
            for (uint64_t k = uint64_t(i) * i; k < crossed.size(); k += 2 * i)
#include <openssl/mem.h>
                crossed[k] = true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        return out;
#include <openssl/mem.h>
    }();
#include <openssl/mem.h>
    constexpr size_t span = 1 << 16;
#include <openssl/mem.h>
    Owned<bignum_ctx, BN_CTX_free> context(BN_CTX_new());
#include <openssl/mem.h>
    Number start(BN_new()), q(BN_new()), less(BN_new()), two(BN_new()), power(BN_new());
#include <openssl/mem.h>
    BN_set_word(two.get(), 2);
#include <openssl/mem.h>
    auto passes = [&](const bignum_st* n, bignum_st* below) { // Fermat's test, which is quick
#include <openssl/mem.h>
        return BN_copy(below, n) && BN_sub_word(below, 1) && BN_mod_exp(power.get(), two.get(), below, n, context.get()) && BN_is_one(power.get());
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    while (true) {
#include <openssl/mem.h>
        if (!BN_rand(start.get(), bits, 1, 1)) // the two highest bits are set
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        uint64_t now = BN_mod_word(start.get(), step);
#include <openssl/mem.h>
        if (!BN_add_word(start.get(), (rest + step - now) % step))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        std::vector<bool> crossed(span); // [i]: start + i * step has a small factor, or its half has
#include <openssl/mem.h>
        for (uint32_t prime : small) {
#include <openssl/mem.h>
            uint64_t first = BN_mod_word(start.get(), prime), by = step % prime;
#include <openssl/mem.h>
            if (!by) {
#include <openssl/mem.h>
                if (first <= 1)
#include <openssl/mem.h>
                    return false; // there is none
#include <openssl/mem.h>
                continue;
#include <openssl/mem.h>
            }
#include <openssl/mem.h>
            uint64_t inverse = 1; // of `by`, by Fermat
#include <openssl/mem.h>
            for (uint64_t base = by, e = prime - 2; e; e >>= 1, base = base * base % prime)
#include <openssl/mem.h>
                if (e & 1)
#include <openssl/mem.h>
                    inverse = inverse * base % prime;
#include <openssl/mem.h>
            for (uint64_t bad : { uint64_t(0), uint64_t(1) }) // p % prime == 1 is q % prime == 0
#include <openssl/mem.h>
                for (uint64_t i = (bad + prime - first) % prime * inverse % prime; i < span; i += prime)
#include <openssl/mem.h>
                    crossed[i] = true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        for (size_t i = 0; i < span; i++) {
#include <openssl/mem.h>
            if (crossed[i])
#include <openssl/mem.h>
                continue;
#include <openssl/mem.h>
            if (!BN_copy(p, start.get()) || !BN_add_word(p, i * step) || !BN_rshift1(q.get(), p))
#include <openssl/mem.h>
                return false;
#include <openssl/mem.h>
            if (BN_num_bits(p) != static_cast<unsigned>(bits))
#include <openssl/mem.h>
                break;
#include <openssl/mem.h>
            if (passes(q.get(), less.get()) && passes(p, less.get()) && BN_is_prime_ex(q.get(), 64, context.get(), nullptr) == 1 && BN_is_prime_ex(p, 64, context.get(), nullptr) == 1)
#include <openssl/mem.h>
                return true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// A prime p with p % step == rest, for any step. The library's own search never ends for some.
#include <openssl/mem.h>
static bool primeWith(bignum_st* p, int bits, bool safe, const bignum_st* step, const bignum_st* rest)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    Owned<bignum_ctx, BN_CTX_free> context(BN_CTX_new());
#include <openssl/mem.h>
    Number over(BN_new()), half(BN_new());
#include <openssl/mem.h>
    if (!BN_gcd(over.get(), step, rest, context.get()) || !BN_is_one(over.get()))
#include <openssl/mem.h>
        return false; // all such numbers have a factor
#include <openssl/mem.h>
    // Enough to find one if there is any: of numbers with n bits, one in 0.7 n is a prime.
#include <openssl/mem.h>
    for (int64_t left = 10000 + int64_t(bits) * bits * (safe ? 16 : 1); left > 0;) {
#include <openssl/mem.h>
        if (!BN_rand(p, bits, 0, 0) || !BN_nnmod(over.get(), p, step, context.get()) || !BN_sub(p, p, over.get()) || !BN_add(p, p, rest))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        for (int i = 0; i < 64 && left > 0; i++, left--, BN_add(p, p, step)) {
#include <openssl/mem.h>
            int size = static_cast<int>(BN_num_bits(p));
#include <openssl/mem.h>
            if (size > bits)
#include <openssl/mem.h>
                break;
#include <openssl/mem.h>
            if (size == bits && BN_is_odd(p) && BN_is_prime_ex(p, 64, context.get(), nullptr) == 1
#include <openssl/mem.h>
                && (!safe || (BN_rshift1(half.get(), p) && BN_is_prime_ex(half.get(), 64, context.get(), nullptr) == 1)))
#include <openssl/mem.h>
                return true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    return false;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static void addPart(std::string& out, const uint8_t* bytes, size_t n)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    uint32_t size = static_cast<uint32_t>(n);
#include <openssl/mem.h>
    out.append(reinterpret_cast<char*>(&size), 4).append(reinterpret_cast<const char*>(bytes), n);
#include <openssl/mem.h>
}
#include <openssl/mem.h>
static bool addNumber(std::string& out, const bignum_st* n)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    std::string bytes;
#include <openssl/mem.h>
    bool ok = answerNumber(n, bytes);
#include <openssl/mem.h>
    addPart(out, data(bytes), bytes.size());
#include <openssl/mem.h>
    return ok;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
using Dsa = Owned<dsa_st, DSA_free>;
#include <openssl/mem.h>
// p, q, g, the public number, and the secret one if there is one
#include <openssl/mem.h>
static Dsa dsaKey(const std::vector<std::string>& a)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    Dsa key(DSA_new());
#include <openssl/mem.h>
    DSA_set0_pqg(key.get(), numberOf(a[0]).release(), numberOf(a[1]).release(), numberOf(a[2]).release());
#include <openssl/mem.h>
    DSA_set0_key(key.get(), numberOf(a[3]).release(), a[4].empty() ? nullptr : numberOf(a[4]).release());
#include <openssl/mem.h>
    return key;
#include <openssl/mem.h>
}
#include <openssl/mem.h>
static bool dsaCall(const std::string& op, const env_md_st* md, int bits, int divisor, const std::vector<std::string>& a, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    if (op == "@dsa-generate") {
#include <openssl/mem.h>
        Owned<evp_pkey_ctx_st, EVP_PKEY_CTX_free> context(EVP_PKEY_CTX_new_id(116, nullptr));
#include <openssl/mem.h>
        evp_pkey_st* made = nullptr;
#include <openssl/mem.h>
        if (EVP_PKEY_paramgen_init(context.get()) <= 0 || EVP_PKEY_CTX_set_dsa_paramgen_bits(context.get(), bits) <= 0
#include <openssl/mem.h>
            || (divisor > 0 && EVP_PKEY_CTX_set_dsa_paramgen_q_bits(context.get(), divisor) <= 0) || EVP_PKEY_paramgen(context.get(), &made) <= 0)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        Pkey owner(made);
#include <openssl/mem.h>
        dsa_st* key = EVP_PKEY_get0_DSA(made);
#include <openssl/mem.h>
        if (!key || !DSA_generate_key(key))
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        const bignum_st *p, *q, *g, *open, *secret;
#include <openssl/mem.h>
        DSA_get0_pqg(key, &p, &q, &g);
#include <openssl/mem.h>
        DSA_get0_key(key, &open, &secret);
#include <openssl/mem.h>
        return addNumber(out, p) && addNumber(out, q) && addNumber(out, g) && addNumber(out, open) && addNumber(out, secret);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    Dsa key = dsaKey(a);
#include <openssl/mem.h>
    uint8_t digest[64];
#include <openssl/mem.h>
    unsigned n = 0;
#include <openssl/mem.h>
    size_t size = a[1].size();
#include <openssl/mem.h>
    if (!md || !EVP_Digest(a[5].data(), a[5].size(), digest, &n, md, nullptr))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    if (op == "@dsa-sign") {
#include <openssl/mem.h>
        Owned<dsa_sig_st, DSA_SIG_free> signature(DSA_do_sign(digest, n, key.get()));
#include <openssl/mem.h>
        if (!signature)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        const bignum_st *r, *s;
#include <openssl/mem.h>
        DSA_SIG_get0(signature.get(), &r, &s);
#include <openssl/mem.h>
        out.resize(2 * size);
#include <openssl/mem.h>
        return BN_bn2bin_padded(data(out), size, r) && BN_bn2bin_padded(data(out) + size, size, s);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    out.assign(1, '\0');
#include <openssl/mem.h>
    if (a[6].size() != 2 * size)
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    Owned<dsa_sig_st, DSA_SIG_free> signature(DSA_SIG_new());
#include <openssl/mem.h>
    DSA_SIG_set0(signature.get(), BN_bin2bn(data(a[6]), size, nullptr), BN_bin2bn(data(a[6]) + size, size, nullptr));
#include <openssl/mem.h>
    out[0] = DSA_do_verify(digest, n, signature.get(), key.get()) == 1;
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// What a PKCS #12 file has: the key as PKCS #8, its certificate, and the other certificates, each
#include <openssl/mem.h>
// empty if it is not there. If that fails: one byte that says why.
#include <openssl/mem.h>
static void openBundle(const std::string& bundle, const char* password, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    const uint8_t* at = data(bundle);
#include <openssl/mem.h>
    Owned<pkcs12_st, PKCS12_free> file(d2i_PKCS12(nullptr, &at, bundle.size()));
#include <openssl/mem.h>
    if (!file)
#include <openssl/mem.h>
        return void(out = "1");
#include <openssl/mem.h>
    if (!PKCS12_verify_mac(file.get(), password, password ? static_cast<int>(strlen(password)) : 0) && !(!password && PKCS12_verify_mac(file.get(), "", 0)))
#include <openssl/mem.h>
        return void(out = "2");
#include <openssl/mem.h>
    evp_pkey_st* key = nullptr;
#include <openssl/mem.h>
    x509_st* own = nullptr;
#include <openssl/mem.h>
    stack_st* others = nullptr;
#include <openssl/mem.h>
    bool ok = PKCS12_parse(file.get(), password, &key, &own, &others);
#include <openssl/mem.h>
    auto add = [&](x509_st* certificate) {
#include <openssl/mem.h>
        uint8_t* der = nullptr;
#include <openssl/mem.h>
        int n = certificate ? i2d_X509(certificate, &der) : 0;
#include <openssl/mem.h>
        addPart(out, der, static_cast<size_t>(std::max(n, 0)));
#include <openssl/mem.h>
        OPENSSL_free(der);
#include <openssl/mem.h>
        X509_free(certificate);
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    if (ok) {
#include <openssl/mem.h>
        alignas(16) uint8_t builder[256]; // a CBB is less than half of this
#include <openssl/mem.h>
        uint8_t* der = nullptr;
#include <openssl/mem.h>
        size_t n = 0;
#include <openssl/mem.h>
        CBB_zero(builder);
#include <openssl/mem.h>
        if (key && (!CBB_init(builder, 0) || !EVP_marshal_private_key(builder, key) || !CBB_finish(builder, &der, &n))) {
#include <openssl/mem.h>
            CBB_cleanup(builder);
#include <openssl/mem.h>
            ok = false;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        addPart(out, der, n);
#include <openssl/mem.h>
        if (der)
#include <openssl/mem.h>
            OPENSSL_cleanse(der, n);
#include <openssl/mem.h>
        OPENSSL_free(der);
#include <openssl/mem.h>
        add(own);
#include <openssl/mem.h>
        for (size_t i = 0; others && i < OPENSSL_sk_num(others); i++)
#include <openssl/mem.h>
            add(static_cast<x509_st*>(OPENSSL_sk_value(others, i)));
#include <openssl/mem.h>
        if (others)
#include <openssl/mem.h>
            OPENSSL_sk_free(others);
#include <openssl/mem.h>
        EVP_PKEY_free(key);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (!ok)
#include <openssl/mem.h>
        out = "3";
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// -1: it failed; else `out` has the answer.
#include <openssl/mem.h>
// Keccak with 24 rounds (SHAKE) or 12 (TurboSHAKE), FIPS 202 and RFC 9861. The library has only the former,
#include <openssl/mem.h>
// and not with the padding that cSHAKE needs.
#include <openssl/mem.h>
static void keccak(uint64_t (&s)[25], int rounds)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    static constexpr uint64_t CONSTANTS[24] = {
#include <openssl/mem.h>
        0x1, 0x8082, 0x800000000000808a, 0x8000000080008000, 0x808b, 0x80000001, 0x8000000080008081, 0x8000000000008009,
#include <openssl/mem.h>
        0x8a, 0x88, 0x80008009, 0x8000000a, 0x8000808b, 0x800000000000008b, 0x8000000000008089, 0x8000000000008003,
#include <openssl/mem.h>
        0x8000000000008002, 0x8000000000000080, 0x800a, 0x800000008000000a, 0x8000000080008081, 0x8000000000008080, 0x80000001, 0x8000000080008008,
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    static constexpr int TURNS[24] = { 1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44 };
#include <openssl/mem.h>
    static constexpr int PLACES[24] = { 10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1 };
#include <openssl/mem.h>
    auto turn = [](uint64_t x, int n) { return x << n | x >> (64 - n); };
#include <openssl/mem.h>
    for (int round = 24 - rounds; round < 24; round++) {
#include <openssl/mem.h>
        uint64_t c[5];
#include <openssl/mem.h>
        for (int i = 0; i < 5; i++)
#include <openssl/mem.h>
            c[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
#include <openssl/mem.h>
        for (int i = 0; i < 5; i++) {
#include <openssl/mem.h>
            uint64_t d = c[(i + 4) % 5] ^ turn(c[(i + 1) % 5], 1);
#include <openssl/mem.h>
            for (int j = 0; j < 25; j += 5)
#include <openssl/mem.h>
                s[i + j] ^= d;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        uint64_t moved = s[1];
#include <openssl/mem.h>
        for (int i = 0; i < 24; i++) {
#include <openssl/mem.h>
            uint64_t next = s[PLACES[i]];
#include <openssl/mem.h>
            s[PLACES[i]] = turn(moved, TURNS[i]);
#include <openssl/mem.h>
            moved = next;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        for (int j = 0; j < 25; j += 5) {
#include <openssl/mem.h>
            uint64_t row[5];
#include <openssl/mem.h>
            memcpy(row, s + j, sizeof row);
#include <openssl/mem.h>
            for (int i = 0; i < 5; i++)
#include <openssl/mem.h>
                s[i + j] = row[i] ^ (~row[(i + 1) % 5] & row[(i + 2) % 5]);
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        s[0] ^= CONSTANTS[round];
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
}
#include <openssl/mem.h>
static std::string sponge(int rounds, size_t rate, uint8_t suffix, std::string_view text, size_t length)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    uint64_t state[25] = {};
#include <openssl/mem.h>
    auto* bytes = reinterpret_cast<uint8_t*>(state); // little-endian, as all machines of bao are
#include <openssl/mem.h>
    auto take = [&](std::string_view piece) { for (size_t i = 0; i < piece.size(); i++) bytes[i] ^= static_cast<uint8_t>(piece[i]); };
#include <openssl/mem.h>
    for (; text.size() >= rate; text.remove_prefix(rate)) {
#include <openssl/mem.h>
        take(text.substr(0, rate));
#include <openssl/mem.h>
        keccak(state, rounds);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    take(text);
#include <openssl/mem.h>
    bytes[text.size()] ^= suffix;
#include <openssl/mem.h>
    bytes[rate - 1] ^= 0x80;
#include <openssl/mem.h>
    std::string out;
#include <openssl/mem.h>
    out.reserve(length);
#include <openssl/mem.h>
    while (out.size() < length) {
#include <openssl/mem.h>
        keccak(state, rounds);
#include <openssl/mem.h>
        out.append(reinterpret_cast<char*>(bytes), std::min(rate, length - out.size()));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    return out;
#include <openssl/mem.h>
}
#include <openssl/mem.h>
// KT128 (rate 168) and KT256 (rate 136): a tree of TurboSHAKE over pieces of 8 KiB
#include <openssl/mem.h>
static std::string kangaroo(size_t rate, std::string text, const std::string& customization, size_t length)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    constexpr size_t PIECE = 8192;
#include <openssl/mem.h>
    auto count = [](size_t n) {
#include <openssl/mem.h>
        std::string out;
#include <openssl/mem.h>
        for (; n; n >>= 8)
#include <openssl/mem.h>
            out.insert(out.begin(), static_cast<char>(n));
#include <openssl/mem.h>
        out.push_back(static_cast<char>(out.size()));
#include <openssl/mem.h>
        return out;
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    text += customization;
#include <openssl/mem.h>
    text += count(customization.size());
#include <openssl/mem.h>
    if (text.size() <= PIECE)
#include <openssl/mem.h>
        return sponge(12, rate, 0x07, text, length);
#include <openssl/mem.h>
    std::string_view all = text;
#include <openssl/mem.h>
    std::string node(all.substr(0, PIECE));
#include <openssl/mem.h>
    node.append("\x03\0\0\0\0\0\0\0", 8);
#include <openssl/mem.h>
    size_t pieces = 0;
#include <openssl/mem.h>
    for (size_t at = PIECE; at < all.size(); at += PIECE, pieces++)
#include <openssl/mem.h>
        node += sponge(12, rate, 0x0b, all.substr(at, PIECE), rate == 168 ? 32 : 64);
#include <openssl/mem.h>
    node += count(pieces);
#include <openssl/mem.h>
    node += "\xff\xff";
#include <openssl/mem.h>
    return sponge(12, rate, 0x06, node, length);
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
static bool chacha(bool seal, const std::string& key, const std::string& nonce, const std::string& extra, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    if (key.size() != 32 || nonce.size() != 12 || (!seal && in.size() < 16))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    Owned<evp_aead_ctx_st, EVP_AEAD_CTX_free> context(EVP_AEAD_CTX_new(EVP_aead_chacha20_poly1305(), data(key), key.size(), 16));
#include <openssl/mem.h>
    size_t n = 0;
#include <openssl/mem.h>
    out.resize(in.size() + 16);
#include <openssl/mem.h>
    if (!context || !(seal ? EVP_AEAD_CTX_seal : EVP_AEAD_CTX_open)(context.get(), data(out), &n, out.size(), data(nonce), nonce.size(), data(in), in.size(), data(extra), extra.size()))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out.resize(n);
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// AES-OCB, RFC 7253, which the library does not have
#include <openssl/mem.h>
static bool ocb(bool seal, size_t tagLength, const std::string& key, const std::string& nonce, const std::string& extra, const std::string& in, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    struct Block { uint8_t b[16] = {}; };
#include <openssl/mem.h>
    alignas(16) uint8_t forward[256], backward[256]; // an AES_KEY is 244 bytes
#include <openssl/mem.h>
    auto* open = reinterpret_cast<aes_key_st*>(forward);
#include <openssl/mem.h>
    auto* shut = reinterpret_cast<aes_key_st*>(backward);
#include <openssl/mem.h>
    unsigned bits = static_cast<unsigned>(key.size() * 8);
#include <openssl/mem.h>
    if (nonce.empty() || nonce.size() > 15 || (!seal && in.size() < tagLength) || AES_set_encrypt_key(data(key), bits, open) || AES_set_decrypt_key(data(key), bits, shut))
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    auto add = [](Block& to, const Block& from) { for (int i = 0; i < 16; i++) to.b[i] ^= from.b[i]; };
#include <openssl/mem.h>
    auto twice = [](const Block& x) {
#include <openssl/mem.h>
        Block y;
#include <openssl/mem.h>
        for (int i = 0; i < 16; i++)
#include <openssl/mem.h>
            y.b[i] = static_cast<uint8_t>(x.b[i] << 1 | (i < 15 ? x.b[i + 1] >> 7 : 0));
#include <openssl/mem.h>
        if (x.b[0] & 0x80)
#include <openssl/mem.h>
            y.b[15] ^= 0x87;
#include <openssl/mem.h>
        return y;
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    auto encrypt = [&](Block x) { AES_encrypt(x.b, x.b, open); return x; };
#include <openssl/mem.h>
    Block star = encrypt({}), dollar = twice(star);
#include <openssl/mem.h>
    std::vector<Block> l { twice(dollar) };
#include <openssl/mem.h>
    while (l.size() < 40)
#include <openssl/mem.h>
        l.push_back(twice(l.back()));
#include <openssl/mem.h>
    // The hash of the additional data
#include <openssl/mem.h>
    Block sum, offset;
#include <openssl/mem.h>
    size_t at = 0;
#include <openssl/mem.h>
    for (size_t i = 1; at + 16 <= extra.size(); at += 16, i++) {
#include <openssl/mem.h>
        Block x;
#include <openssl/mem.h>
        memcpy(x.b, extra.data() + at, 16);
#include <openssl/mem.h>
        add(offset, l[static_cast<size_t>(__builtin_ctzll(i))]);
#include <openssl/mem.h>
        add(x, offset);
#include <openssl/mem.h>
        add(sum, encrypt(x));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (at < extra.size()) {
#include <openssl/mem.h>
        Block x;
#include <openssl/mem.h>
        memcpy(x.b, extra.data() + at, extra.size() - at);
#include <openssl/mem.h>
        x.b[extra.size() - at] = 0x80;
#include <openssl/mem.h>
        add(offset, star);
#include <openssl/mem.h>
        add(x, offset);
#include <openssl/mem.h>
        add(sum, encrypt(x));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    // The first offset, from the nonce
#include <openssl/mem.h>
    Block start;
#include <openssl/mem.h>
    start.b[0] = static_cast<uint8_t>((tagLength * 8 % 128) << 1);
#include <openssl/mem.h>
    memcpy(start.b + 16 - nonce.size(), nonce.data(), nonce.size());
#include <openssl/mem.h>
    start.b[15 - nonce.size()] |= 1;
#include <openssl/mem.h>
    unsigned bottom = start.b[15] & 63;
#include <openssl/mem.h>
    start.b[15] &= 0xc0;
#include <openssl/mem.h>
    Block top = encrypt(start);
#include <openssl/mem.h>
    uint8_t stretch[25] = {};
#include <openssl/mem.h>
    memcpy(stretch, top.b, 16);
#include <openssl/mem.h>
    for (int i = 0; i < 8; i++)
#include <openssl/mem.h>
        stretch[16 + i] = top.b[i] ^ top.b[i + 1];
#include <openssl/mem.h>
    for (unsigned i = 0; i < 16; i++)
#include <openssl/mem.h>
        offset.b[i] = static_cast<uint8_t>((stretch[i + bottom / 8] << 8 | stretch[i + bottom / 8 + 1]) >> (8 - bottom % 8));
#include <openssl/mem.h>
    size_t size = seal ? in.size() : in.size() - tagLength;
#include <openssl/mem.h>
    std::string made(size, '\0');
#include <openssl/mem.h>
    Block check;
#include <openssl/mem.h>
    at = 0;
#include <openssl/mem.h>
    for (size_t i = 1; at + 16 <= size; at += 16, i++) {
#include <openssl/mem.h>
        Block x;
#include <openssl/mem.h>
        memcpy(x.b, in.data() + at, 16);
#include <openssl/mem.h>
        add(offset, l[static_cast<size_t>(__builtin_ctzll(i))]);
#include <openssl/mem.h>
        if (seal)
#include <openssl/mem.h>
            add(check, x);
#include <openssl/mem.h>
        add(x, offset);
#include <openssl/mem.h>
        (seal ? AES_encrypt : AES_decrypt)(x.b, x.b, seal ? open : shut);
#include <openssl/mem.h>
        add(x, offset);
#include <openssl/mem.h>
        if (!seal)
#include <openssl/mem.h>
            add(check, x);
#include <openssl/mem.h>
        memcpy(made.data() + at, x.b, 16);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (size_t left = size - at) {
#include <openssl/mem.h>
        add(offset, star);
#include <openssl/mem.h>
        Block pad = encrypt(offset), plain;
#include <openssl/mem.h>
        for (size_t i = 0; i < left; i++) {
#include <openssl/mem.h>
            made[at + i] = static_cast<char>(static_cast<uint8_t>(in[at + i]) ^ pad.b[i]);
#include <openssl/mem.h>
            plain.b[i] = static_cast<uint8_t>(seal ? in[at + i] : made[at + i]);
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        plain.b[left] = 0x80;
#include <openssl/mem.h>
        add(check, plain);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    add(check, offset);
#include <openssl/mem.h>
    add(check, dollar);
#include <openssl/mem.h>
    Block tag = encrypt(check);
#include <openssl/mem.h>
    add(tag, sum);
#include <openssl/mem.h>
    if (seal) {
#include <openssl/mem.h>
        out = std::move(made);
#include <openssl/mem.h>
        out.append(reinterpret_cast<char*>(tag.b), tagLength);
#include <openssl/mem.h>
        return true;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    uint8_t wrong = 0;
#include <openssl/mem.h>
    for (size_t i = 0; i < tagLength; i++)
#include <openssl/mem.h>
        wrong |= static_cast<uint8_t>(tag.b[i] ^ static_cast<uint8_t>(in[size + i]));
#include <openssl/mem.h>
    if (wrong)
#include <openssl/mem.h>
        return false;
#include <openssl/mem.h>
    out = std::move(made);
#include <openssl/mem.h>
    return true;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
// ML-DSA and ML-KEM. A private key is its seed.
#include <openssl/mem.h>
static bool latticeCall(const std::string& op, const std::string& name, const std::vector<std::string>& a, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    struct Signs {
#include <openssl/mem.h>
        const char* name;
#include <openssl/mem.h>
        size_t open, secret, signature;
#include <openssl/mem.h>
        decltype(&ml_dsa_44_keypair_internal) make;
#include <openssl/mem.h>
        decltype(&ml_dsa_44_sign) sign;
#include <openssl/mem.h>
        decltype(&ml_dsa_44_verify) verify;
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    static constexpr Signs SIGNS[] = {
#include <openssl/mem.h>
        { "ML-DSA-44", 1312, 2560, 2420, ml_dsa_44_keypair_internal, ml_dsa_44_sign, ml_dsa_44_verify },
#include <openssl/mem.h>
        { "ML-DSA-65", 1952, 4032, 3309, ml_dsa_65_keypair_internal, ml_dsa_65_sign, ml_dsa_65_verify },
#include <openssl/mem.h>
        { "ML-DSA-87", 2592, 4896, 4627, ml_dsa_87_keypair_internal, ml_dsa_87_sign, ml_dsa_87_verify },
#include <openssl/mem.h>
    };
#include <openssl/mem.h>
    for (const Signs& kind : SIGNS) {
#include <openssl/mem.h>
        if (name != kind.name)
#include <openssl/mem.h>
            continue;
#include <openssl/mem.h>
        if (op == "@pq-verify") { // the public key, the data, the signature and the context
#include <openssl/mem.h>
            bool ok = a[0].size() == kind.open && a[2].size() == kind.signature && kind.verify(data(a[0]), data(a[2]), a[2].size(), data(a[1]), a[1].size(), data(a[3]), a[3].size()) == 1;
#include <openssl/mem.h>
            out.assign(1, static_cast<char>(ok));
#include <openssl/mem.h>
            return true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        std::string open(kind.open, '\0'), secret(kind.secret, '\0');
#include <openssl/mem.h>
        if (a[0].size() != 32 || kind.make(data(open), data(secret), data(a[0])) != 1)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        if (op == "@pq-public") {
#include <openssl/mem.h>
            out = std::move(open);
#include <openssl/mem.h>
            return true;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        size_t n = kind.signature;
#include <openssl/mem.h>
        out.resize(n);
#include <openssl/mem.h>
        return op == "@pq-sign" && kind.sign(data(secret), data(out), &n, data(a[1]), a[1].size(), data(a[2]), a[2].size()) == 1 && n == kind.signature;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    struct Hides { const char *name, *known; size_t open, text; };
#include <openssl/mem.h>
    static constexpr Hides HIDES[] = { { "ML-KEM-512", "MLKEM512", 800, 768 }, { "ML-KEM-768", "MLKEM768", 1184, 1088 }, { "ML-KEM-1024", "MLKEM1024", 1568, 1568 } };
#include <openssl/mem.h>
    for (const Hides& kind : HIDES) {
#include <openssl/mem.h>
        if (name != kind.name)
#include <openssl/mem.h>
            continue;
#include <openssl/mem.h>
        int id = OBJ_sn2nid(kind.known);
#include <openssl/mem.h>
        size_t shared = 32;
#include <openssl/mem.h>
        if (op == "@pq-seal") { // to a public key: the text and the secret in it
#include <openssl/mem.h>
            Owned<evp_pkey_st, EVP_PKEY_free> key(a[0].size() == kind.open ? EVP_PKEY_kem_new_raw_public_key(id, data(a[0]), a[0].size()) : nullptr);
#include <openssl/mem.h>
            Owned<evp_pkey_ctx_st, EVP_PKEY_CTX_free> context(key ? EVP_PKEY_CTX_new(key.get(), nullptr) : nullptr);
#include <openssl/mem.h>
            size_t n = kind.text;
#include <openssl/mem.h>
            out.resize(n + shared);
#include <openssl/mem.h>
            return context && EVP_PKEY_encapsulate(context.get(), data(out), &n, data(out) + n, &shared) == 1;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        Owned<evp_pkey_ctx_st, EVP_PKEY_CTX_free> maker(EVP_PKEY_CTX_new_id(OBJ_sn2nid("KEM"), nullptr));
#include <openssl/mem.h>
        evp_pkey_st* made = nullptr;
#include <openssl/mem.h>
        size_t seed = a[0].size();
#include <openssl/mem.h>
        if (seed != 64 || !maker || EVP_PKEY_CTX_kem_set_params(maker.get(), id) != 1 || EVP_PKEY_keygen_init(maker.get()) != 1 || EVP_PKEY_keygen_deterministic(maker.get(), &made, data(a[0]), &seed) != 1)
#include <openssl/mem.h>
            return false;
#include <openssl/mem.h>
        Owned<evp_pkey_st, EVP_PKEY_free> key(made);
#include <openssl/mem.h>
        if (op == "@pq-public") {
#include <openssl/mem.h>
            size_t n = kind.open;
#include <openssl/mem.h>
            out.resize(n);
#include <openssl/mem.h>
            return EVP_PKEY_get_raw_public_key(key.get(), data(out), &n) == 1;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        Owned<evp_pkey_ctx_st, EVP_PKEY_CTX_free> context(EVP_PKEY_CTX_new(key.get(), nullptr));
#include <openssl/mem.h>
        out.resize(shared);
#include <openssl/mem.h>
        return op == "@pq-open" && context && a[1].size() == kind.text && EVP_PKEY_decapsulate(context.get(), data(out), &shared, data(a[1]), a[1].size()) == 1;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    return false;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
int64_t cipherCall(const std::string& head, const std::string& body, std::string& out)
#include <openssl/mem.h>
{
#include <openssl/mem.h>
    std::vector<std::string> words, a;
#include <openssl/mem.h>
    for (size_t at = 0; at < head.size();) {
#include <openssl/mem.h>
        size_t end = std::min(head.find('\0', at), head.size());
#include <openssl/mem.h>
        words.push_back(head.substr(at, end - at));
#include <openssl/mem.h>
        at = end + 1;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    for (size_t at = 0; at + 4 <= body.size();) {
#include <openssl/mem.h>
        uint32_t n;
#include <openssl/mem.h>
        memcpy(&n, body.data() + at, 4);
#include <openssl/mem.h>
        a.push_back(body.substr(at + 4, n));
#include <openssl/mem.h>
        at += 4 + size_t(n);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    words.resize(std::max<size_t>(words.size(), 5));
#include <openssl/mem.h>
    a.resize(std::max<size_t>(a.size(), 7));
#include <openssl/mem.h>
    const std::string &op = words[0], &name = words[1];
#include <openssl/mem.h>
    auto number = [&](size_t i) { return atoi(words[i].c_str()); };
#include <openssl/mem.h>
    const env_md_st* md = EVP_get_digestbyname(name.c_str());
#include <openssl/mem.h>
    ERR_clear_error();
#include <openssl/mem.h>
    auto verdict = [&](bool ok) { return ok ? 0 : -1; };
#include <openssl/mem.h>

#include <openssl/mem.h>
    if (op.starts_with("@s-"))
#include <openssl/mem.h>
        return verdict(streamCall(op, name, number(2), number(3), a, out));
#include <openssl/mem.h>
    if (op.starts_with("@dsa-"))
#include <openssl/mem.h>
        return verdict(dsaCall(op, md, number(2), number(3), a, out));
#include <openssl/mem.h>
    if (op.starts_with("@pq-"))
#include <openssl/mem.h>
        return verdict(latticeCall(op, name, a, out));
#include <openssl/mem.h>
    if (op == "@sponge") { // the rounds, the rate, the suffix and the length
#include <openssl/mem.h>
        out = sponge(atoi(name.c_str()), static_cast<size_t>(number(2)), static_cast<uint8_t>(number(3)), a[0], strtoul(words[4].c_str(), nullptr, 10));
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@kangaroo") { // the rate and the length
#include <openssl/mem.h>
        out = kangaroo(static_cast<size_t>(number(2)), a[0], a[1], strtoul(words[3].c_str(), nullptr, 10));
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if ((op == "@seal" || op == "@open") && name == "ocb")
#include <openssl/mem.h>
        return verdict(ocb(op == "@seal", static_cast<size_t>(number(2)), a[0], a[1], a[2], a[3], out));
#include <openssl/mem.h>
    if ((op == "@seal" || op == "@open") && name == "chacha")
#include <openssl/mem.h>
        return verdict(chacha(op == "@seal", a[0], a[1], a[2], a[3], out));
#include <openssl/mem.h>
    if (op == "@pkcs12") { // 1 as the second word: with a password
#include <openssl/mem.h>
        openBundle(a[0], number(2) ? a[1].c_str() : nullptr, out);
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@cipher-info") { // the lengths of the key, the IV and a block, the mode and the number
#include <openssl/mem.h>
        const evp_cipher_st* kind = EVP_get_cipherbyname(name.c_str());
#include <openssl/mem.h>
        if (!kind)
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        out = std::to_string(EVP_CIPHER_key_length(kind)) + " " + std::to_string(EVP_CIPHER_iv_length(kind)) + " " + std::to_string(EVP_CIPHER_block_size(kind)) + " " + std::to_string(EVP_CIPHER_mode(kind)) + " " + std::to_string(EVP_CIPHER_nid(kind));
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@power") { // of a[0], with the exponent a[1], modulo a[2]
#include <openssl/mem.h>
        Owned<bignum_ctx, BN_CTX_free> context(BN_CTX_new());
#include <openssl/mem.h>
        Number base = numberOf(a[0]), exponent = numberOf(a[1]), modulus = numberOf(a[2]), result(BN_new());
#include <openssl/mem.h>
        return verdict(!BN_is_zero(modulus.get()) && BN_mod_exp(result.get(), base.get(), exponent.get(), modulus.get(), context.get()) && answerNumber(result.get(), out));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@prime" && !a[0].empty() && !(number(3) && number(2) >= 128 && a[0].size() <= 2 && a[1].size() <= 2 && (a[0].back() & 3) == 0)) {
#include <openssl/mem.h>
        Number result(BN_new()), add = numberOf(a[0]), rest = numberOf(a[1]);
#include <openssl/mem.h>
        if (a[1].empty())
#include <openssl/mem.h>
            BN_set_word(rest.get(), number(3) ? 3 : 1);
#include <openssl/mem.h>
        return verdict(primeWith(result.get(), number(2), number(3), add.get(), rest.get()) && answerNumber(result.get(), out));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@prime") { // bits, 1 for a safe one; what it is modulo a[0]: a[1]
#include <openssl/mem.h>
        Number result(BN_new()), add = numberOf(a[0]), rest = numberOf(a[1]);
#include <openssl/mem.h>
        if (number(3) && number(2) >= 128 && a[0].size() <= 2 && a[1].size() <= 2) {
#include <openssl/mem.h>
            uint64_t step = a[0].empty() ? 4 : BN_mod_word(add.get(), 65536), modulo = a[0].empty() ? 3 : a[1].empty() ? 1 : BN_mod_word(rest.get(), 65536);
#include <openssl/mem.h>
            if (step % 4 == 0 && modulo % 4 == 3 && modulo < step)
#include <openssl/mem.h>
                return verdict(safePrime(result.get(), number(2), step, modulo) && answerNumber(result.get(), out));
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        return verdict(BN_generate_prime_ex(result.get(), number(2), number(3), a[0].empty() ? nullptr : add.get(), a[1].empty() ? nullptr : rest.get(), nullptr) && answerNumber(result.get(), out));
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@is-prime") {
#include <openssl/mem.h>
        Owned<bignum_ctx, BN_CTX_free> context(BN_CTX_new());
#include <openssl/mem.h>
        int answer = BN_is_prime_ex(numberOf(a[0]).get(), number(2), context.get(), nullptr);
#include <openssl/mem.h>
        out.assign(1, static_cast<char>(answer == 1));
#include <openssl/mem.h>
        return verdict(answer >= 0);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@rsa-private" || op == "@rsa-public") { // RSA the other way around, as old signatures are made
#include <openssl/mem.h>
        bool secret = op == "@rsa-private";
#include <openssl/mem.h>
        Owned<rsa_st, RSA_free> rsa(secret ? RSA_private_key_from_bytes(data(a[0]), a[0].size()) : RSA_public_key_from_bytes(data(a[0]), a[0].size()));
#include <openssl/mem.h>
        if (!rsa)
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        out.resize(RSA_size(rsa.get()));
#include <openssl/mem.h>
        int n = (secret ? RSA_private_encrypt : RSA_public_decrypt)(a[1].size(), data(a[1]), data(out), rsa.get(), number(2));
#include <openssl/mem.h>
        if (n < 0)
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        out.resize(static_cast<size_t>(n));
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@cipher")
#include <openssl/mem.h>
        return verdict(cipher(name, number(2), number(3), a[0], a[1], a[2], out));
#include <openssl/mem.h>
    if (op == "@counter")
#include <openssl/mem.h>
        return verdict(counter(a[0], a[1], static_cast<unsigned>(number(2)), a[2], out));
#include <openssl/mem.h>
    if (op == "@seal" || op == "@open")
#include <openssl/mem.h>
        return verdict(gcm(op == "@seal", static_cast<size_t>(number(2)), a[0], a[1], a[2], a[3], out));
#include <openssl/mem.h>
    if (op == "@wrap" || op == "@unwrap")
#include <openssl/mem.h>
        return verdict(wrap(op == "@wrap", a[0], a[1], out));
#include <openssl/mem.h>

#include <openssl/mem.h>
    if (op.starts_with("@ec-")) {
#include <openssl/mem.h>
        int curve = name == "P-224" ? 713 : name == "P-521" ? 716 : name == "secp256k1" ? 714 : name == "P-384" ? 715 : name == "P-256" ? 415 : 0;
#include <openssl/mem.h>
        size_t size = name == "P-224" ? 28 : name == "P-521" ? 66 : name == "P-384" ? 48 : 32;
#include <openssl/mem.h>
        if (!curve)
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        if (op == "@ec-generate") {
#include <openssl/mem.h>
            EcKey key(EC_KEY_new_by_curve_name(curve));
#include <openssl/mem.h>
            out.resize(size);
#include <openssl/mem.h>
            return verdict(EC_KEY_generate_key(key.get()) && BN_bn2bin_padded(data(out), size, EC_KEY_get0_private_key(key.get())));
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        if (op == "@ec-check")
#include <openssl/mem.h>
            return verdict(ecKey(curve, nullptr, &a[0]) != nullptr);
#include <openssl/mem.h>
        if (op == "@ec-expand") { // a compressed point
#include <openssl/mem.h>
            EcKey key = ecKey(curve, nullptr, &a[0]);
#include <openssl/mem.h>
            out.resize(1 + 2 * size);
#include <openssl/mem.h>
            return verdict(key && EC_POINT_point2oct(EC_KEY_get0_group(key.get()), EC_KEY_get0_public_key(key.get()), 4, data(out), out.size(), nullptr) == out.size());
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        if (op == "@ec-verify") {
#include <openssl/mem.h>
            EcKey key = ecKey(curve, nullptr, &a[0]);
#include <openssl/mem.h>
            const env_md_st* hash = EVP_get_digestbyname(words[2].c_str());
#include <openssl/mem.h>
            uint8_t digest[64];
#include <openssl/mem.h>
            unsigned n = 0;
#include <openssl/mem.h>
            if (!key || !hash || !EVP_Digest(a[1].data(), a[1].size(), digest, &n, hash, nullptr))
#include <openssl/mem.h>
                return -1;
#include <openssl/mem.h>
            out.assign(1, '\0');
#include <openssl/mem.h>
            if (a[2].size() != 2 * size)
#include <openssl/mem.h>
                return 0;
#include <openssl/mem.h>
            Owned<ecdsa_sig_st, ECDSA_SIG_free> signature(ECDSA_SIG_new());
#include <openssl/mem.h>
            ECDSA_SIG_set0(signature.get(), BN_bin2bn(data(a[2]), size, nullptr), BN_bin2bn(data(a[2]) + size, size, nullptr));
#include <openssl/mem.h>
            out[0] = ECDSA_do_verify(digest, n, signature.get(), key.get()) == 1;
#include <openssl/mem.h>
            return 0;
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        EcKey key = ecKey(curve, &a[0], nullptr);
#include <openssl/mem.h>
        if (!key)
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        const ec_group_st* group = EC_KEY_get0_group(key.get());
#include <openssl/mem.h>
        if (op == "@ec-public") {
#include <openssl/mem.h>
            out.resize(1 + 2 * size);
#include <openssl/mem.h>
            return verdict(EC_POINT_point2oct(group, EC_KEY_get0_public_key(key.get()), 4, data(out), out.size(), nullptr) == out.size());
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        if (op == "@ec-agree") {
#include <openssl/mem.h>
            EcKey other = ecKey(curve, nullptr, &a[1]);
#include <openssl/mem.h>
            out.resize(size);
#include <openssl/mem.h>
            return verdict(other && ECDH_compute_key(out.data(), size, EC_KEY_get0_public_key(other.get()), key.get(), nullptr) == static_cast<int>(size));
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        if (op == "@ec-sign") {
#include <openssl/mem.h>
            const env_md_st* hash = EVP_get_digestbyname(words[2].c_str());
#include <openssl/mem.h>
            uint8_t digest[64];
#include <openssl/mem.h>
            unsigned n = 0;
#include <openssl/mem.h>
            if (!hash || !EVP_Digest(a[1].data(), a[1].size(), digest, &n, hash, nullptr))
#include <openssl/mem.h>
                return -1;
#include <openssl/mem.h>
            Owned<ecdsa_sig_st, ECDSA_SIG_free> signature(ECDSA_do_sign(digest, n, key.get()));
#include <openssl/mem.h>
            if (!signature)
#include <openssl/mem.h>
                return -1;
#include <openssl/mem.h>
            const bignum_st *r, *s;
#include <openssl/mem.h>
            ECDSA_SIG_get0(signature.get(), &r, &s);
#include <openssl/mem.h>
            out.resize(2 * size);
#include <openssl/mem.h>
            return verdict(BN_bn2bin_padded(data(out), size, r) && BN_bn2bin_padded(data(out) + size, size, s));
#include <openssl/mem.h>
        }
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>

#include <openssl/mem.h>
    if (op == "@rsa-generate") {
#include <openssl/mem.h>
        Owned<rsa_st, RSA_free> rsa(RSA_new());
#include <openssl/mem.h>
        Owned<bignum_st, BN_free> e(BN_bin2bn(data(a[0]), a[0].size(), nullptr));
#include <openssl/mem.h>
        uint8_t* der = nullptr;
#include <openssl/mem.h>
        size_t n = 0;
#include <openssl/mem.h>
        if (!BN_is_odd(e.get()) || BN_is_one(e.get())) // with 1 the library would not come back
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        if (!RSA_generate_key_ex(rsa.get(), number(2), e.get(), nullptr) || !RSA_private_key_to_bytes(&der, &n, rsa.get()))
#include <openssl/mem.h>
            return -1;
#include <openssl/mem.h>
        out.assign(reinterpret_cast<char*>(der), n);
#include <openssl/mem.h>
        OPENSSL_free(der);
#include <openssl/mem.h>
        return 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@rsa-encrypt" || op == "@rsa-decrypt")
#include <openssl/mem.h>
        return verdict((md || number(2) != 4) && rsaCrypt(op == "@rsa-encrypt", md, EVP_get_digestbyname(words[3].c_str()), number(2), a[0], a[1], a[2], out));
#include <openssl/mem.h>

#include <openssl/mem.h>
    if (!md)
#include <openssl/mem.h>
        return -1;
#include <openssl/mem.h>
    if (op == "@rsa-sign")
#include <openssl/mem.h>
        return verdict(rsaSignature(true, md, EVP_get_digestbyname(words[3].c_str()), number(2), a[0], a[1], a[2], out) == 1);
#include <openssl/mem.h>
    if (op == "@rsa-verify") {
#include <openssl/mem.h>
        int ok = rsaSignature(false, md, EVP_get_digestbyname(words[3].c_str()), number(2), a[0], a[1], a[2], out);
#include <openssl/mem.h>
        out.assign(1, static_cast<char>(ok == 1));
#include <openssl/mem.h>
        return ok < 0 ? -1 : 0;
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    if (op == "@hash" || op == "@hmac") {
#include <openssl/mem.h>
        unsigned n = 0;
#include <openssl/mem.h>
        out.resize(EVP_MD_size(md));
#include <openssl/mem.h>
        return verdict(op == "@hash" ? EVP_Digest(a[0].data(), a[0].size(), data(out), &n, md, nullptr) == 1 : HMAC(md, a[0].data(), a[0].size(), data(a[1]), a[1].size(), data(out), &n) != nullptr);
#include <openssl/mem.h>
    }
#include <openssl/mem.h>
    out.resize(static_cast<size_t>(std::max(0, number(2))));
#include <openssl/mem.h>
    if (op == "@pbkdf2")
#include <openssl/mem.h>
        return verdict(PKCS5_PBKDF2_HMAC(a[0].data(), a[0].size(), data(a[1]), a[1].size(), static_cast<uint32_t>(strtoul(words[3].c_str(), nullptr, 10)), md, out.size(), data(out)));
#include <openssl/mem.h>
    if (op == "@hkdf")
#include <openssl/mem.h>
        return verdict(HKDF(data(out), out.size(), md, data(a[0]), a[0].size(), data(a[1]), a[1].size(), data(a[2]), a[2].size()));
#include <openssl/mem.h>
    return -1;
#include <openssl/mem.h>
}
#include <openssl/mem.h>

#include <openssl/mem.h>
} // namespace bao
#include <openssl/mem.h>
