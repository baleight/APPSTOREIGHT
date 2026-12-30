/* identita.h - la chiave e il certificato di questo iPad. L'impronta (SHA-256 del certificato) e' come gli altri lo riconoscono: si fa una volta sola */
static SSL_CTX *cx_srv, *cx_cli;
static char pem[4096]; static int pem_n;
/* nel portiere, prima di dividersi: legge o crea il file */
static int id_file(const char *dir)
{
    char p[260], t[270]; int f, n; struct stat s; BIO *b; EVP_PKEY *k; X509 *x; X509_NAME *nm; char *d; unsigned char ser[8];
    snprintf(p, sizeof p, "%s/chiave.pem", dir); snprintf(t, sizeof t, "%s~", p);
    if ((f = open(p, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)) >= 0) {
        n = fstat(f, &s) || !S_ISREG(s.st_mode) ? -1 : read(f, pem, sizeof pem - 1); close(f);
        if (n > 0) { b = BIO_new_mem_buf(pem, n); k = PEM_read_bio_PrivateKey(b, 0, 0, 0); x = PEM_read_bio_X509(b, 0, 0, 0); f = k && x && X509_check_private_key(x, k); BIO_free(b); EVP_PKEY_free(k); X509_free(x); if (f) { pem_n = n; return 0; } }
    }
    if (!(k = EVP_EC_gen("P-256")) || !(x = X509_new()) || RAND_bytes(ser, 8) != 1) return -1;
    ser[0] &= 0x7f; X509_set_version(x, 2); { BIGNUM *bn = BN_bin2bn(ser, 8, 0); BN_to_ASN1_INTEGER(bn, X509_get_serialNumber(x)); BN_free(bn); }
    ASN1_TIME_set_string_X509(X509_getm_notBefore(x), "20200101000000Z"); ASN1_TIME_set_string_X509(X509_getm_notAfter(x), "20491231235959Z");      /* l'orologio dell'iPad puo' essere indietro */
    X509_set_pubkey(x, k); nm = X509_NAME_new(); X509_NAME_add_entry_by_txt(nm, "CN", MBSTRING_ASC, (const unsigned char *)"SendEight", -1, -1, 0);
    X509_set_subject_name(x, nm); X509_set_issuer_name(x, nm); X509_NAME_free(nm); if (!X509_sign(x, k, EVP_sha256())) return -1;
    b = BIO_new(BIO_s_mem()); PEM_write_bio_PrivateKey(b, k, 0, 0, 0, 0, 0); PEM_write_bio_X509(b, x); n = BIO_get_mem_data(b, &d);
    if (n <= 0 || n >= (int)sizeof pem) return -1;
    memcpy(pem, d, pem_n = n); BIO_free(b); EVP_PKEY_free(k); X509_free(x);
    mkdir(dir, 0700); unlink(t);
    if ((f = open(t, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600)) < 0) return 0;                 /* non si salva: vale fino alla chiusura */
    if (write(f, pem, pem_n) != pem_n || fsync(f) || rename(t, p)) unlink(t);
    close(f); return 0;
}
static int nessun_controllo(int ok, X509_STORE_CTX *c) { (void)ok; (void)c; return 1; }        /* i certificati sono autofirmati: conta l'impronta, che guarda http.h */
static int id_prepara(void)
{
    BIO *b = BIO_new_mem_buf(pem, pem_n); EVP_PKEY *k = PEM_read_bio_PrivateKey(b, 0, 0, 0); X509 *x = PEM_read_bio_X509(b, 0, 0, 0); unsigned char h[32]; unsigned n = 32; int i;
    BIO_free(b); if (!k || !x || !X509_digest(x, EVP_sha256(), h, &n)) return -1;
    esadecimale(impronta, h, 32); cx_srv = SSL_CTX_new(TLS_server_method()); cx_cli = SSL_CTX_new(TLS_client_method());
    for (i = 0; i < 2; i++) {
        SSL_CTX *c = i ? cx_cli : cx_srv; if (!c) return -1;
        SSL_CTX_set_min_proto_version(c, TLS1_2_VERSION); SSL_CTX_set_mode(c, SSL_MODE_AUTO_RETRY);
        SSL_CTX_set_ciphersuites(c, "TLS_CHACHA20_POLY1305_SHA256:TLS_AES_128_GCM_SHA256:TLS_AES_256_GCM_SHA384");         /* sull'A4 ChaCha20 e' il piu' veloce */
        SSL_CTX_set_cipher_list(c, "ECDHE+CHACHA20:ECDHE+AESGCM");
        if (SSL_CTX_use_certificate(c, x) != 1 || SSL_CTX_use_PrivateKey(c, k) != 1) return -1;
    }
    SSL_CTX_set_options(cx_srv, SSL_OP_CIPHER_SERVER_PREFERENCE | SSL_OP_NO_RENEGOTIATION); SSL_CTX_set_num_tickets(cx_srv, 0); SSL_CTX_set_session_cache_mode(cx_srv, SSL_SESS_CACHE_OFF);
    SSL_CTX_set_verify(cx_cli, SSL_VERIFY_PEER, nessun_controllo); EVP_PKEY_free(k); X509_free(x);
    OPENSSL_cleanse(pem, sizeof pem); return 0;
}
