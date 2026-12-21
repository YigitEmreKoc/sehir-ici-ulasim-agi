#ifndef _WIN32
#define _POSIX_C_SOURCE 199309L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define TABLE_SIZE 50021 // büyük verilerde denemek için arttırılmıs kapasite (asal sayı, 50.000 durağa kadar dengeli dağılım)
#define INF 999999

// 1. GRAF KENAR YAPISI
typedef struct Edge {
    char hedef_durak_id[20];
    int sure;
    char vasita_turu[30];
    struct Edge* next;
} Edge;

//  2. DURAK YAPISI (Hash Table & Graf Düğümü)
typedef struct Station {
    char id[20];
    char ad[50];
    char gecen_hatlar[10][20];
    int hat_sayisi;
    Edge* komsular;
    struct Station* next;
    int idx; // dizi tabanlı algoritmalardaki sıra numarası (0..n-1)

    // Dijkstra Algoritması Değişkenleri
    int mesafe;
    int ziyaret_edildi;
    char onceki_durak_id[20];
    char kullanilan_vasita[30];
} Station;

// Bir rota algoritmasının sonucu (karşılaştırma ve performans deneyi için)
typedef struct Sonuc {
    int mesafe;      // toplam seyahat süresi (dk), yol yoksa INF
    int adim;        // rotadaki bağlantı sayısı
    int aktarma;     // vasıta değişimi sayısı
    double ms;       // hesaplama süresi
    long long islem; // gevşetme / inceleme sayısı
} Sonuc;

// YÜKSEK ÇÖZÜNÜRLÜKLÜ ZAMANLAYICI
// clock() Windows'ta yaklaşık 1 ms çözünürlüklüdür; küçük ölçümler için yetersiz kalır.
double zaman_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER frekans;
    LARGE_INTEGER sayac;
    if (frekans.QuadPart == 0) QueryPerformanceFrequency(&frekans);
    QueryPerformanceCounter(&sayac);
    return (double)sayac.QuadPart * 1000.0 / (double)frekans.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

// Deneylerin tekrarlanabilir olması için sabit tohumlu rastgele sayı üreteci (xorshift32).
// Windows'ta RAND_MAX = 32767 olduğu için rand() 50.000 durağı kapsayamaz.
unsigned int rng_durum = 42;
unsigned int rng(void) {
    unsigned int x = rng_durum;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return rng_durum = x;
}

// HASH TABLE
Station* durak_tablosu[TABLE_SIZE];
int durak_sayisi = 0;
int graf_degisti = 1; // dizi indeksinin yeniden kurulması gerekiyor mu

// Eski fonksiyon: karakter kodlarını toplar. Sıra bilgisi kaybolur ("D12" ile "D21" aynı kovaya düşer)
// ve "D1".."D50000" kimlikleri yalnızca ~117-360 aralığına toplanır. Karşılaştırma için tutuluyor.
// Zaman: O(k), k = kimlik uzunluğu.
unsigned int hash_toplam(const char* id) {
    unsigned int toplam = 0;
    for (int i = 0; id[i] != '\0'; i++) toplam += (unsigned char)id[i];
    return toplam % TABLE_SIZE;
}

// djb2: h = h * 33 + c. Karakterin konumu da sonuca katılır, kimlikler tabloya dengeli dağılır.
// Zaman: O(k).
unsigned int hash_djb2(const char* id) {
    unsigned long h = 5381;
    for (int i = 0; id[i] != '\0'; i++) h = ((h << 5) + h) + (unsigned char)id[i];
    return (unsigned int)(h % TABLE_SIZE);
}

unsigned int (*hash_fonksiyonu)(const char*) = hash_djb2;

Station* durak_olustur(char* id, char* ad) {
    Station* yeni = (Station*)malloc(sizeof(Station));
    strncpy(yeni->id, id, sizeof(yeni->id) - 1);
    yeni->id[sizeof(yeni->id) - 1] = '\0';
    strncpy(yeni->ad, ad, sizeof(yeni->ad) - 1);
    yeni->ad[sizeof(yeni->ad) - 1] = '\0';
    yeni->hat_sayisi = 0;
    yeni->komsular = NULL;
    yeni->next = NULL;
    yeni->idx = -1;
    return yeni;
}

// Zaman: ortalama O(1 + α), α = n / TABLE_SIZE (zincir uzunluğu).
void durak_ekle(char* id, char* ad) {
    int index = hash_fonksiyonu(id);
    Station* yeni = durak_olustur(id, ad);

    if (durak_tablosu[index] == NULL) {
        durak_tablosu[index] = yeni;
    } else {
        Station* temp = durak_tablosu[index];
        while (temp->next != NULL) temp = temp->next;
        temp->next = yeni;
    }
    durak_sayisi++;
    graf_degisti = 1;
}

// Hashing ile arama. Zaman: ortalama O(1 + α), en kötü O(n).
Station* durak_bul(char* id) {
    int index = hash_fonksiyonu(id);
    Station* temp = durak_tablosu[index];
    while (temp != NULL) {
        if (strcmp(temp->id, id) == 0) return temp;
        temp = temp->next;
    }
    return NULL;
}

void duraga_hat_ekle(char* durak_id, char* hat_adi) {
    Station* durak = durak_bul(durak_id);
    if (durak == NULL) return;
    if (durak->hat_sayisi >= 10) return;

    for (int i = 0; i < durak->hat_sayisi; i++) {
        if (strcmp(durak->gecen_hatlar[i], hat_adi) == 0) return;
    }
    strncpy(durak->gecen_hatlar[durak->hat_sayisi], hat_adi, 19);
    durak->gecen_hatlar[durak->hat_sayisi][19] = '\0';
    durak->hat_sayisi++;
}

void baglanti_ekle(char* kaynak_id, char* hedef_id, int sure, char* vasita_turu) {
    Station* kaynak = durak_bul(kaynak_id);
    Station* hedef = durak_bul(hedef_id);

    if (kaynak != NULL && hedef != NULL) {
        Edge* yeni_baglanti = (Edge*)malloc(sizeof(Edge));
        strncpy(yeni_baglanti->hedef_durak_id, hedef_id, 19);
        yeni_baglanti->hedef_durak_id[19] = '\0';
        yeni_baglanti->sure = sure;
        strncpy(yeni_baglanti->vasita_turu, vasita_turu, 29);
        yeni_baglanti->vasita_turu[29] = '\0';

        yeni_baglanti->next = kaynak->komsular;
        kaynak->komsular = yeni_baglanti;
        graf_degisti = 1;
    }
}

// 3. GÜNCELLEME İŞLEMİ
void baglanti_guncelle(char* kaynak_id, char* hedef_id, char* vasita_turu, int yeni_sure) {
    Station* kaynak = durak_bul(kaynak_id);
    if (kaynak == NULL) {
        printf("Hata: Kaynak durak bulunamadi.\n");
        return;
    }
    if (yeni_sure <= 0) {
        printf("Hata: Sure pozitif olmali (Dijkstra negatif olmayan agirlik ister).\n");
        return;
    }

    Edge* temp = kaynak->komsular;
    int bulundu = 0;
    while (temp != NULL) {
        if (strcmp(temp->hedef_durak_id, hedef_id) == 0 && strcmp(temp->vasita_turu, vasita_turu) == 0) {
            temp->sure = yeni_sure;
            bulundu = 1;
            graf_degisti = 1;
            printf("[BASARILI] Rota suresi %d dakika olarak guncellendi.\n", yeni_sure);
            break;
        }
        temp = temp->next;
    }
    if (!bulundu) printf("Hata: Baglanti bulunamadi.\n");
}

// 4. SİLME İŞLEMİ (Graf ve Bellek Temizliği)
// Zaman: O(TABLE_SIZE + V + E) — gelen kenarları bulmak için tüm graf taranır.
void durak_sil(char* id) {
    int index = hash_fonksiyonu(id);
    Station* temp = durak_tablosu[index];
    Station* onceki = NULL;

    while (temp != NULL && strcmp(temp->id, id) != 0) {
        onceki = temp;
        temp = temp->next;
    }
    if (temp == NULL) {
        printf("Hata: Durak bulunamadi!\n");
        return;
    }

    for (int i = 0; i < TABLE_SIZE; i++) {
        Station* s = durak_tablosu[i];
        while (s != NULL) {
            Edge* e_temp = s->komsular;
            Edge* e_onceki = NULL;
            while (e_temp != NULL) {
                if (strcmp(e_temp->hedef_durak_id, id) == 0) {
                    if (e_onceki == NULL) s->komsular = e_temp->next;
                    else e_onceki->next = e_temp->next;

                    Edge* silinecek = e_temp;
                    e_temp = e_temp->next;
                    free(silinecek);
                } else {
                    e_onceki = e_temp;
                    e_temp = e_temp->next;
                }
            }
            s = s->next;
        }
    }

    Edge* kendi_kenari = temp->komsular;
    while (kendi_kenari != NULL) {
        Edge* sil = kendi_kenari;
        kendi_kenari = kendi_kenari->next;
        free(sil);
    }

    if (onceki == NULL) durak_tablosu[index] = temp->next;
    else onceki->next = temp->next;

    free(temp);
    durak_sayisi--;
    graf_degisti = 1;
    printf("[BASARILI] %s ID'li durak sistemden kalici olarak silindi.\n", id);
}

// Tüm durak ve bağlantıları bellekten siler (performans deneyinde veri seti değiştirilirken).
void tabloyu_temizle(void) {
    for (int i = 0; i < TABLE_SIZE; i++) {
        Station* s = durak_tablosu[i];
        while (s != NULL) {
            Edge* e = s->komsular;
            while (e != NULL) { Edge* sil = e; e = e->next; free(sil); }
            Station* sil_s = s;
            s = s->next;
            free(sil_s);
        }
        durak_tablosu[i] = NULL;
    }
    durak_sayisi = 0;
    graf_degisti = 1;
}

//  DOSYA OKUMA
void duraklari_yukle(char* dosya_adi) {
    FILE *dosya = fopen(dosya_adi, "r");
    if (dosya == NULL) {
        printf("[UYARI] %s acilamadi.\n", dosya_adi);
        return;
    }
    char satir[256];
    int sayac = 0;
    while (fgets(satir, sizeof(satir), dosya)) {
        char *id = strtok(satir, ",\n\r");
        char *ad = strtok(NULL, ",\n\r");
        if (id != NULL && ad != NULL) {
            durak_ekle(id, ad);
            sayac++;
        }
    }
    fclose(dosya);
    printf("[SISTEM] %d adet durak yuklendi.\n", sayac);
}

void baglantilari_yukle(char* dosya_adi) {
    FILE *dosya = fopen(dosya_adi, "r");
    if (dosya == NULL) {
        printf("[UYARI] %s acilamadi.\n", dosya_adi);
        return;
    }
    char satir[256];
    int sayac = 0;
    while (fgets(satir, sizeof(satir), dosya)) {
        char *kaynak = strtok(satir, ",\n\r");
        char *hedef = strtok(NULL, ",\n\r");
        char *sure_str = strtok(NULL, ",\n\r");
        char *vasita = strtok(NULL, ",\n\r");

        if (kaynak != NULL && hedef != NULL && sure_str != NULL && vasita != NULL) {
            int sure = atoi(sure_str);
            baglanti_ekle(kaynak, hedef, sure, vasita);
            duraga_hat_ekle(kaynak, vasita);
            duraga_hat_ekle(hedef, vasita);
            sayac++;
        }
    }
    fclose(dosya);
    printf("[SISTEM] %d adet baglanti yuklendi.\n", sayac);
}

//  MIN-HEAP (ÖNCELİKLİ KUYRUK)
// Dizi ihtiyaç oldukça büyür (realloc). Sabit boyutlu dizi büyük graflarda taşabiliyordu.
typedef struct MinHeapNode {
    char durak_id[20];
    int mesafe;
} MinHeapNode;

MinHeapNode* heap = NULL;
int heap_boyutu = 0;
int heap_kapasite = 0;

// Zaman: O(log n)
void heap_ekle(char* id, int mesafe) {
    if (heap_boyutu == heap_kapasite) {
        heap_kapasite = heap_kapasite ? heap_kapasite * 2 : 1024;
        heap = (MinHeapNode*)realloc(heap, heap_kapasite * sizeof(MinHeapNode));
    }
    int i = heap_boyutu++;
    heap[i].mesafe = mesafe;
    strcpy(heap[i].durak_id, id);
    while (i != 0 && heap[(i - 1) / 2].mesafe > heap[i].mesafe) {
        MinHeapNode temp = heap[i];
        heap[i] = heap[(i - 1) / 2];
        heap[(i - 1) / 2] = temp;
        i = (i - 1) / 2;
    }
}

// Zaman: O(log n)
MinHeapNode heap_cikar() {
    if (heap_boyutu <= 0) { MinHeapNode bos = {"", -1}; return bos; }
    if (heap_boyutu == 1) { heap_boyutu--; return heap[0]; }
    MinHeapNode root = heap[0];
    heap[0] = heap[heap_boyutu - 1];
    heap_boyutu--;
    int i = 0;
    while (1) {
        int sol = 2 * i + 1, sag = 2 * i + 2, en_kucuk = i;
        if (sol < heap_boyutu && heap[sol].mesafe < heap[en_kucuk].mesafe) en_kucuk = sol;
        if (sag < heap_boyutu && heap[sag].mesafe < heap[en_kucuk].mesafe) en_kucuk = sag;
        if (en_kucuk != i) {
            MinHeapNode temp = heap[i];
            heap[i] = heap[en_kucuk];
            heap[en_kucuk] = temp;
            i = en_kucuk;
        } else break;
    }
    return root;
}

// stack yapisi
// rotayı düzeltmek için lifo yapisi
typedef struct StackNode {
    char adim[100];
    struct StackNode* next;
} StackNode;

StackNode* stack_tepe = NULL;

void stack_push(char* metin) {
    StackNode* yeni = (StackNode*)malloc(sizeof(StackNode));
    strncpy(yeni->adim, metin, sizeof(yeni->adim) - 1);
    yeni->adim[sizeof(yeni->adim) - 1] = '\0';
    yeni->next = stack_tepe;
    stack_tepe = yeni;
}

int stack_pop(char* hedef) {
    if (stack_tepe == NULL) return 0;
    StackNode* silinecek = stack_tepe;
    strcpy(hedef, silinecek->adim);
    stack_tepe = stack_tepe->next;
    free(silinecek);
    return 1;
}

// DIJKSTRA ALGORİTMASI (Açgözlü yaklaşım + Min-Heap)
// Her adımda kuyruktaki en küçük mesafeli durak kesinleştirilir (açgözlü seçim).
// Zaman: O((V + E) log V)   Bellek: O(V + E) (heap'te tekrar eden kayıtlar dahil)
// Kenar ağırlıkları negatif olmamalıdır.
Sonuc en_kisa_rotayi_bul(char* baslangic_id, char* hedef_id, int yazdir) {
    Sonuc r = {INF, 0, 0, 0.0, 0};
    double t0 = zaman_ms();

    for (int i = 0; i < TABLE_SIZE; i++) {
        Station* temp = durak_tablosu[i];
        while (temp != NULL) {
            temp->mesafe = INF;
            temp->ziyaret_edildi = 0;
            strcpy(temp->onceki_durak_id, "");
            temp = temp->next;
        }
    }

    Station* baslangic = durak_bul(baslangic_id);
    Station* hedef = durak_bul(hedef_id);

    if (baslangic == NULL || hedef == NULL) {
        if (yazdir) printf("Hata: Baslangic veya hedef durak bulunamadi!\n");
        r.mesafe = -1;
        return r;
    }

    baslangic->mesafe = 0;
    heap_boyutu = 0;
    heap_ekle(baslangic_id, 0);

    while (heap_boyutu > 0) {
        MinHeapNode min_node = heap_cikar();
        Station* u = durak_bul(min_node.durak_id);

        if (u->ziyaret_edildi) continue;
        u->ziyaret_edildi = 1;
        if (strcmp(u->id, hedef_id) == 0) break;

        Edge* komsu_kenar = u->komsular;
        while (komsu_kenar != NULL) {
            Station* v = durak_bul(komsu_kenar->hedef_durak_id);
            r.islem++;
            if (v != NULL && !v->ziyaret_edildi && u->mesafe + komsu_kenar->sure < v->mesafe) {
                v->mesafe = u->mesafe + komsu_kenar->sure;
                strcpy(v->onceki_durak_id, u->id);
                strcpy(v->kullanilan_vasita, komsu_kenar->vasita_turu);
                heap_ekle(v->id, v->mesafe);
            }
            komsu_kenar = komsu_kenar->next;
        }
    }
    r.ms = zaman_ms() - t0;
    r.mesafe = hedef->mesafe;

    if (hedef->mesafe != INF) {
        // Rota özeti: adım ve aktarma sayısı
        Station* temp = hedef;
        char* son_vasita = NULL;
        while (strcmp(temp->id, baslangic_id) != 0) {
            r.adim++;
            if (son_vasita != NULL && strcmp(son_vasita, temp->kullanilan_vasita) != 0) r.aktarma++;
            son_vasita = temp->kullanilan_vasita;
            temp = durak_bul(temp->onceki_durak_id);
        }
    }

    if (!yazdir) return r;

    if (hedef->mesafe == INF) {
        printf("\nBaglanti bulunamadi!\n");
    } else {
        printf("\n EN KISA ROTA\n");
        printf("Toplam Seyahat Suresi: %d Dakika\n", hedef->mesafe);

        // Yığın kullanarak rotayı düzeltme
        Station* temp = hedef;
        while (strcmp(temp->id, baslangic_id) != 0) {
            char adim_metni[100];
            snprintf(adim_metni, sizeof(adim_metni), "(%s) -> %s", temp->kullanilan_vasita, temp->ad);
            stack_push(adim_metni); // Son giren (LIFO)
            temp = durak_bul(temp->onceki_durak_id);
        }

        printf("Guzergah: %s ", baslangic->ad);
        char cikan_adim[100];
        while (stack_pop(cikan_adim)) { // İlk çıkar (LIFO)
            printf("%s ", cikan_adim);
        }
        printf("\n");
    }
    return r;
}

// GRAF İNDEKSİ (dizi tabanlı algoritmalar için)
// Bellman-Ford, BFS ve dizi tabanlı Dijkstra durakları 0..n-1 numaralarıyla kullanır.
// Kenarlar kaynağa göre gruplanmış tek dizide tutulur: i. durağın kenarları ilk[i] .. ilk[i+1]-1.
// Kurulum: O(TABLE_SIZE + V + E) zaman, O(V + E) bellek. Graf değişmedikçe yeniden kurulmaz.
Station** dugumler = NULL;
int* ilk = NULL;
int* k_kaynak = NULL;
int* k_hedef = NULL;
int* k_sure = NULL;
Edge** k_edge = NULL;
int* onceki_kenar = NULL; // rota geri izleme: v'ye gelinen kenarın numarası
int n_dugum = 0, m_kenar = 0;

void indeks_olustur(void) {
    if (!graf_degisti) return;
    free(dugumler); free(ilk); free(k_kaynak); free(k_hedef); free(k_sure); free(k_edge); free(onceki_kenar);

    int n = 0, m = 0;
    for (int i = 0; i < TABLE_SIZE; i++)
        for (Station* s = durak_tablosu[i]; s != NULL; s = s->next) {
            n++;
            for (Edge* e = s->komsular; e != NULL; e = e->next) m++;
        }

    dugumler = (Station**)malloc((n + 1) * sizeof(Station*));
    ilk = (int*)malloc((n + 1) * sizeof(int));
    k_kaynak = (int*)malloc((m + 1) * sizeof(int));
    k_hedef = (int*)malloc((m + 1) * sizeof(int));
    k_sure = (int*)malloc((m + 1) * sizeof(int));
    k_edge = (Edge**)malloc((m + 1) * sizeof(Edge*));
    onceki_kenar = (int*)malloc((n + 1) * sizeof(int));

    int j = 0;
    for (int i = 0; i < TABLE_SIZE; i++)
        for (Station* s = durak_tablosu[i]; s != NULL; s = s->next) {
            s->idx = j;
            dugumler[j++] = s;
        }

    j = 0;
    for (int i = 0; i < n; i++) {
        ilk[i] = j;
        for (Edge* e = dugumler[i]->komsular; e != NULL; e = e->next) {
            Station* h = durak_bul(e->hedef_durak_id);
            if (h == NULL) continue;
            k_kaynak[j] = i;
            k_hedef[j] = h->idx;
            k_sure[j] = e->sure;
            k_edge[j] = e;
            j++;
        }
    }
    ilk[n] = j;
    n_dugum = n;
    m_kenar = j;
    graf_degisti = 0;
}

// onceki_kenar dizisini kullanarak rotanın adım/aktarma/toplam süresini hesaplar.
void dizi_rota_ozeti(int s, int t, Sonuc* r) {
    int v = t, toplam = 0;
    char* son_vasita = NULL;
    r->adim = 0;
    r->aktarma = 0;
    while (v != s) {
        int e = onceki_kenar[v];
        r->adim++;
        toplam += k_sure[e];
        if (son_vasita != NULL && strcmp(son_vasita, k_edge[e]->vasita_turu) != 0) r->aktarma++;
        son_vasita = k_edge[e]->vasita_turu;
        v = k_kaynak[e];
    }
    r->mesafe = toplam;
}

// Yığın ile güzergahı baştan sona yazdırır (dizi tabanlı algoritmalar için).
void dizi_rotasi_yazdir(int s, int t) {
    int v = t;
    while (v != s) {
        int e = onceki_kenar[v];
        char adim_metni[100];
        snprintf(adim_metni, sizeof(adim_metni), "(%s) -> %s", k_edge[e]->vasita_turu, dugumler[v]->ad);
        stack_push(adim_metni);
        v = k_kaynak[e];
    }
    printf("Guzergah: %s ", dugumler[s]->ad);
    char cikan_adim[100];
    while (stack_pop(cikan_adim)) printf("%s ", cikan_adim);
    printf("\n");
}

// DİZİ TABANLI DIJKSTRA (Açgözlü, öncelikli kuyruk olmadan)
// En küçük mesafeli durak her adımda tüm dizi taranarak bulunur.
// Zaman: O(V^2 + E)   Bellek: O(V)
// Min-heap'in getirdiği kazancı ölçmek için aynı problemi ikinci yolla çözer.
Sonuc dijkstra_dizi(int s, int t) {
    Sonuc r = {INF, 0, 0, 0.0, 0};
    double t0 = zaman_ms();
    int n = n_dugum;
    int* dist = (int*)malloc(n * sizeof(int));
    char* ziyaret = (char*)calloc(n, 1);
    for (int i = 0; i < n; i++) { dist[i] = INF; onceki_kenar[i] = -1; }
    dist[s] = 0;

    for (int tur = 0; tur < n; tur++) {
        int u = -1, en_kucuk = INF;
        for (int v = 0; v < n; v++)
            if (!ziyaret[v] && dist[v] < en_kucuk) { en_kucuk = dist[v]; u = v; }
        r.islem += n;
        if (u == -1) break;
        ziyaret[u] = 1;
        if (u == t) break;
        for (int j = ilk[u]; j < ilk[u + 1]; j++) {
            int v = k_hedef[j];
            r.islem++;
            if (!ziyaret[v] && dist[u] + k_sure[j] < dist[v]) {
                dist[v] = dist[u] + k_sure[j];
                onceki_kenar[v] = j;
            }
        }
    }
    r.ms = zaman_ms() - t0;
    r.mesafe = dist[t];
    if (dist[t] != INF) { dizi_rota_ozeti(s, t, &r); r.mesafe = dist[t]; }
    free(dist);
    free(ziyaret);
    return r;
}

// İNDEKSLİ DIJKSTRA + MIN-HEAP (Açgözlü)
// Orijinal Dijkstra ile aynı algoritma; farkı veriye erişim. Duraklar 0..n-1 numarasıyla dizide,
// heap düğümleri (mesafe, numara) çiftidir: kenar başına string hash ve strcpy yapılmaz,
// her sorguda 50.021 kovalık tablo sıfırlanmaz. Böylece algoritmalar eşit koşulda karşılaştırılır.
// Zaman: O((V + E) log V)   Bellek: O(V + E)
typedef struct IntHeapNode { int mesafe, v; } IntHeapNode;

static void ih_ekle(IntHeapNode* h, int* boyut, int mesafe, int v) {
    int i = (*boyut)++;
    h[i].mesafe = mesafe; h[i].v = v;
    while (i && h[(i - 1) / 2].mesafe > h[i].mesafe) {
        IntHeapNode tmp = h[i]; h[i] = h[(i - 1) / 2]; h[(i - 1) / 2] = tmp;
        i = (i - 1) / 2;
    }
}

static IntHeapNode ih_cikar(IntHeapNode* h, int* boyut) {
    IntHeapNode kok = h[0];
    h[0] = h[--(*boyut)];
    int i = 0;
    while (1) {
        int sol = 2 * i + 1, sag = sol + 1, k = i;
        if (sol < *boyut && h[sol].mesafe < h[k].mesafe) k = sol;
        if (sag < *boyut && h[sag].mesafe < h[k].mesafe) k = sag;
        if (k == i) break;
        IntHeapNode tmp = h[i]; h[i] = h[k]; h[k] = tmp;
        i = k;
    }
    return kok;
}

Sonuc dijkstra_heap_indeks(int s, int t) {
    Sonuc r = {INF, 0, 0, 0.0, 0};
    double t0 = zaman_ms();
    int n = n_dugum, boyut = 0;
    int* dist = (int*)malloc(n * sizeof(int));
    char* ziyaret = (char*)calloc(n, 1);
    IntHeapNode* h = (IntHeapNode*)malloc((m_kenar + 1) * sizeof(IntHeapNode)); // en fazla E+1 ekleme
    for (int i = 0; i < n; i++) { dist[i] = INF; onceki_kenar[i] = -1; }
    dist[s] = 0;
    ih_ekle(h, &boyut, 0, s);
    while (boyut > 0) {
        int u = ih_cikar(h, &boyut).v;
        if (ziyaret[u]) continue;
        ziyaret[u] = 1;
        if (u == t) break;
        for (int j = ilk[u]; j < ilk[u + 1]; j++) {
            int v = k_hedef[j];
            r.islem++;
            if (!ziyaret[v] && dist[u] + k_sure[j] < dist[v]) {
                dist[v] = dist[u] + k_sure[j];
                onceki_kenar[v] = j;
                ih_ekle(h, &boyut, dist[v], v);
            }
        }
    }
    r.ms = zaman_ms() - t0;
    r.mesafe = dist[t];
    if (dist[t] != INF) { dizi_rota_ozeti(s, t, &r); r.mesafe = dist[t]; }
    free(dist); free(ziyaret); free(h);
    return r;
}

// BELLMAN-FORD (Dinamik Programlama)
// Alt problem: d_k(v) = en fazla k bağlantı kullanarak v'ye en kısa süre.
// d_k(v) = min( d_{k-1}(v), min_{(u,v)} d_{k-1}(u) + w(u,v) ). En kısa yol en fazla V-1 kenarlıdır.
// Bir turda hiçbir değer değişmezse erken durulur. V. turda hâlâ iyileşme olursa negatif döngü vardır.
// Zaman: O(V * E) en kötü, erken durma ile pratikte O(D * E) (D = rotadaki en fazla adım)   Bellek: O(V)
Sonuc bellman_ford(int s, int t, int* tur_sayisi, int* negatif_dongu) {
    Sonuc r = {INF, 0, 0, 0.0, 0};
    double t0 = zaman_ms();
    int n = n_dugum, m = m_kenar;
    int* dist = (int*)malloc(n * sizeof(int));
    for (int i = 0; i < n; i++) { dist[i] = INF; onceki_kenar[i] = -1; }
    dist[s] = 0;

    int tur = 0, degisti = 1;
    while (degisti && tur < n) {
        degisti = 0;
        tur++;
        for (int j = 0; j < m; j++) {
            int u = k_kaynak[j], v = k_hedef[j];
            r.islem++;
            if (dist[u] != INF && dist[u] + k_sure[j] < dist[v]) {
                dist[v] = dist[u] + k_sure[j];
                onceki_kenar[v] = j;
                degisti = 1;
            }
        }
    }
    *tur_sayisi = tur;
    *negatif_dongu = (degisti && tur == n);
    r.ms = zaman_ms() - t0;
    r.mesafe = dist[t];
    if (dist[t] != INF && !*negatif_dongu) { dizi_rota_ozeti(s, t, &r); r.mesafe = dist[t]; }
    free(dist);
    return r;
}

// BFS — EN AZ DURAKLI ROTA (Graf gezinme)
// Süreleri yok sayar, en az bağlantılı rotayı bulur. Sonuç süre açısından optimal olmayabilir;
// bu fark "çözüm kalitesi" olarak raporlanır.
// Zaman: O(V + E)   Bellek: O(V)
Sonuc bfs_en_az_durak(int s, int t) {
    Sonuc r = {INF, 0, 0, 0.0, 0};
    double t0 = zaman_ms();
    int n = n_dugum;
    int* kuyruk = (int*)malloc(n * sizeof(int));
    char* gorulen = (char*)calloc(n, 1);
    for (int i = 0; i < n; i++) onceki_kenar[i] = -1;
    int bas = 0, son = 0, bulundu = (s == t);
    kuyruk[son++] = s;
    gorulen[s] = 1;
    while (bas < son && !bulundu) {
        int u = kuyruk[bas++];
        for (int j = ilk[u]; j < ilk[u + 1]; j++) {
            int v = k_hedef[j];
            r.islem++;
            if (!gorulen[v]) {
                gorulen[v] = 1;
                onceki_kenar[v] = j;
                if (v == t) { bulundu = 1; break; }
                kuyruk[son++] = v;
            }
        }
    }
    r.ms = zaman_ms() - t0;
    if (bulundu) dizi_rota_ozeti(s, t, &r);
    free(kuyruk);
    free(gorulen);
    return r;
}

// DOĞRUSAL ARAMA (Linear Search) — hash tablosuyla karşılaştırma için
// Zaman: O(n)
Station* durak_bul_dogrusal(char* id) {
    for (int i = 0; i < n_dugum; i++)
        if (strcmp(dugumler[i]->id, id) == 0) return dugumler[i];
    return NULL;
}

// Hash tablosunu verilen fonksiyonla yeniden kurar (durak yapıları taşınmaz, yalnızca zincirler).
void tabloyu_yeniden_kur(unsigned int (*fn)(const char*)) {
    indeks_olustur();
    for (int i = 0; i < TABLE_SIZE; i++) durak_tablosu[i] = NULL;
    hash_fonksiyonu = fn;
    for (int i = 0; i < n_dugum; i++) {
        Station* s = dugumler[i];
        int k = fn(s->id);
        s->next = durak_tablosu[k];
        durak_tablosu[k] = s;
    }
}

// Bir hash fonksiyonunun dağılımı: dolu kova sayısı ve en uzun zincir.
void hash_istatistik(unsigned int (*fn)(const char*), int* dolu, int* en_uzun) {
    int* sayac = (int*)calloc(TABLE_SIZE, sizeof(int));
    *dolu = 0;
    *en_uzun = 0;
    for (int i = 0; i < n_dugum; i++) {
        int k = fn(dugumler[i]->id);
        if (sayac[k]++ == 0) (*dolu)++;
        if (sayac[k] > *en_uzun) *en_uzun = sayac[k];
    }
    free(sayac);
}

typedef struct AramaSonuc {
    double djb2_us, toplam_us, dogrusal_us; // sorgu başına mikrosaniye
    int djb2_dolu, djb2_max, toplam_dolu, toplam_max;
} AramaSonuc;

// Aynı problem (kimlikle durak bulma) üç yolla: djb2 hash, toplam hash, doğrusal arama.
AramaSonuc arama_karsilastir(int sorgu) {
    AramaSonuc a = {0, 0, 0, 0, 0, 0, 0};
    indeks_olustur();
    if (n_dugum == 0) return a;
    char** idler = (char**)malloc(sorgu * sizeof(char*));
    for (int i = 0; i < sorgu; i++) idler[i] = dugumler[rng() % n_dugum]->id;

    hash_istatistik(hash_djb2, &a.djb2_dolu, &a.djb2_max);
    hash_istatistik(hash_toplam, &a.toplam_dolu, &a.toplam_max);

    volatile int bulunan = 0;
    double t0;

    tabloyu_yeniden_kur(hash_djb2);
    t0 = zaman_ms();
    for (int i = 0; i < sorgu; i++) if (durak_bul(idler[i])) bulunan++;
    a.djb2_us = (zaman_ms() - t0) * 1000.0 / sorgu;

    tabloyu_yeniden_kur(hash_toplam);
    t0 = zaman_ms();
    for (int i = 0; i < sorgu; i++) if (durak_bul(idler[i])) bulunan++;
    a.toplam_us = (zaman_ms() - t0) * 1000.0 / sorgu;
    tabloyu_yeniden_kur(hash_djb2);

    t0 = zaman_ms();
    for (int i = 0; i < sorgu; i++) if (durak_bul_dogrusal(idler[i])) bulunan++;
    a.dogrusal_us = (zaman_ms() - t0) * 1000.0 / sorgu;

    free(idler);
    return a;
}

// ROTA ALGORİTMALARINI KARŞILAŞTIRMA (mevcut veri, kullanıcının seçtiği iki durak)
void rota_karsilastir(char* bas_id, char* hed_id) {
    indeks_olustur();
    Station* b = durak_bul(bas_id);
    Station* h = durak_bul(hed_id);
    if (b == NULL || h == NULL) {
        printf("Hata: Baslangic veya hedef durak bulunamadi!\n");
        return;
    }
    int s = b->idx, t = h->idx, tur = 0, neg = 0;

    printf("\n--- 1) Dijkstra + Min-Heap (Acgozlu) ---");
    Sonuc d1 = en_kisa_rotayi_bul(bas_id, hed_id, 1);

    printf("\n--- 2) Indeksli Dijkstra + Min-Heap (Acgozlu) ---\n");
    Sonuc d5 = dijkstra_heap_indeks(s, t);
    if (d5.mesafe != INF) { printf("Toplam Seyahat Suresi: %d Dakika\n", d5.mesafe); dizi_rotasi_yazdir(s, t); }
    else printf("Baglanti bulunamadi!\n");

    printf("\n--- 3) Dizi tabanli Dijkstra (Acgozlu, heap yok) ---\n");
    Sonuc d2 = dijkstra_dizi(s, t);
    if (d2.mesafe != INF) { printf("Toplam Seyahat Suresi: %d Dakika\n", d2.mesafe); dizi_rotasi_yazdir(s, t); }
    else printf("Baglanti bulunamadi!\n");

    printf("\n--- 4) Bellman-Ford (Dinamik Programlama) ---\n");
    Sonuc d3 = bellman_ford(s, t, &tur, &neg);
    if (neg) printf("Uyari: negatif dongu bulundu!\n");
    else if (d3.mesafe != INF) { printf("Toplam Seyahat Suresi: %d Dakika (%d turda yakinsadi)\n", d3.mesafe, tur); dizi_rotasi_yazdir(s, t); }
    else printf("Baglanti bulunamadi! (%d tur)\n", tur);

    printf("\n--- 5) BFS - En az durakli rota (Graf gezinme) ---\n");
    Sonuc d4 = bfs_en_az_durak(s, t);
    if (d4.mesafe != INF) { printf("Toplam Seyahat Suresi: %d Dakika\n", d4.mesafe); dizi_rotasi_yazdir(s, t); }
    else printf("Baglanti bulunamadi!\n");

    printf("\n%-28s %-14s %8s %6s %9s %12s %12s\n", "Yontem", "Karmasiklik", "Sure(dk)", "Adim", "Aktarma", "Islem", "Hesap(ms)");
    Sonuc tum[5] = {d1, d5, d2, d3, d4};
    const char* ad[5] = {"Dijkstra + Min-Heap (orj.)", "Dijkstra + Min-Heap (indeks)", "Dijkstra (dizi)", "Bellman-Ford (DP)", "BFS (en az durak)"};
    const char* bo[5] = {"O((V+E)logV)", "O((V+E)logV)", "O(V^2+E)", "O(V*E)", "O(V+E)"};
    for (int i = 0; i < 5; i++) {
        if (tum[i].mesafe == INF || tum[i].mesafe < 0)
            printf("%-28s %-14s %8s %6s %9s %12lld %12.4f\n", ad[i], bo[i], "-", "-", "-", tum[i].islem, tum[i].ms);
        else
            printf("%-28s %-14s %8d %6d %9d %12lld %12.4f\n", ad[i], bo[i], tum[i].mesafe, tum[i].adim, tum[i].aktarma, tum[i].islem, tum[i].ms);
    }
    if (d1.mesafe != INF && d1.mesafe >= 0) {
        int ayni = (d1.mesafe == d2.mesafe && d1.mesafe == d3.mesafe && d1.mesafe == d5.mesafe);
        printf("\nDogruluk: Uc Dijkstra surumu ve Bellman-Ford ayni sureyi %s.\n", ayni ? "verdi" : "VERMEDI");
        printf("Cozum kalitesi: BFS rotasi optimal rotadan %d dk (%%%.1f) daha uzun, %d adim daha kisa.\n",
               d4.mesafe - d1.mesafe, 100.0 * (d4.mesafe - d1.mesafe) / (d1.mesafe ? d1.mesafe : 1), d1.adim - d4.adim);
    }
}

// Deney için rastgele ağ üretir: n durak, m yönlü bağlantı, 5-45 dk süre, 6 vasıta türü.
// Dağılım projedeki duraklar.txt / baglantilar.txt dosyalarıyla aynıdır (m = 3n).
void rastgele_ag_uret(int n, int m) {
    const char* vasitalar[6] = {"Metro_M1", "Metro_M4", "Ankaray", "Otobus_220", "Otobus_297", "Minibus"};
    char id[20], ad[50], h[20];
    for (int i = 1; i <= n; i++) {
        snprintf(id, sizeof(id), "D%d", i);
        snprintf(ad, sizeof(ad), "Durak_Adi_%d", i);
        durak_ekle(id, ad);
    }
    for (int k = 0; k < m; k++) {
        int u = rng() % n + 1, v = rng() % n + 1;
        if (u == v) { k--; continue; }
        snprintf(id, sizeof(id), "D%d", u);
        snprintf(h, sizeof(h), "D%d", v);
        char* vas = (char*)vasitalar[rng() % 6];
        baglanti_ekle(id, h, 5 + rng() % 41, vas);
        duraga_hat_ekle(id, vas);
        duraga_hat_ekle(h, vas);
    }
}

// PERFORMANS DENEYİ
// Her boyut için aynı rastgele başlangıç/hedef çiftleri tüm yöntemlerle çözülür.
// Sonuçlar ekrana ve performans_sonuclari.csv dosyasına yazılır.
void performans_deneyi(void) {
    int boyutlar[5] = {100, 1000, 5000, 10000, 50000};
    const int SORGU = 20;
    const int DIZI_DIJKSTRA_SINIRI = 10000; // O(V^2): 50.000 durakta sorgu başına saniyeler sürer
    FILE* csv = fopen("performans_sonuclari.csv", "w");
    if (csv) fprintf(csv, "durak,baglanti,sorgu,ulasilabilir,dijkstra_heap_ms,dijkstra_heap_indeks_ms,dijkstra_dizi_ms,bellman_ford_ms,bfs_ms,"
                          "bf_ortalama_tur,dogru_sonuc,bfs_sure_farki_yuzde,bfs_adim_farki,"
                          "djb2_arama_us,toplam_hash_arama_us,dogrusal_arama_us,djb2_dolu_kova,djb2_en_uzun_zincir,"
                          "toplam_dolu_kova,toplam_en_uzun_zincir,graf_bellek_kb\n");

    printf("\n PERFORMANS DENEYI (her boyutta %d rastgele sorgu, sabit tohum)\n", SORGU);
    printf("\nRota algoritmalari - sorgu basina ortalama hesaplama suresi (ms)\n");
    printf("%7s %8s %6s %12s %12s %12s %12s %10s %8s %8s %11s\n", "Durak", "Baglanti", "Ulasan", "Heap(orj.)", "Heap(indeks)", "Dijk(dizi)",
           "BellmanFord", "BFS", "BF tur", "Dogru", "BFS fark%");

    AramaSonuc aramalar[5];
    double bellekler[5];
    for (int b = 0; b < 5; b++) {
        int n = boyutlar[b], m = 3 * n;
        tabloyu_temizle();
        rng_durum = 42 + n;
        rastgele_ag_uret(n, m);
        indeks_olustur();

        double t_heap = 0, t_hidx = 0, t_dizi = 0, t_bf = 0, t_bfs = 0;
        long long bf_tur = 0;
        int ulasan = 0, dogru = 0, dizi_calisti = (n <= DIZI_DIJKSTRA_SINIRI);
        long long opt_toplam = 0, bfs_toplam = 0, opt_adim = 0, bfs_adim = 0;

        for (int q = 0; q < SORGU; q++) {
            int s = rng() % n, t = rng() % n;
            if (s == t) t = (t + 1) % n;
            Sonuc r1 = en_kisa_rotayi_bul(dugumler[s]->id, dugumler[t]->id, 0);
            int tur = 0, neg = 0;
            Sonuc r3 = bellman_ford(s, t, &tur, &neg);
            Sonuc r4 = bfs_en_az_durak(s, t);
            Sonuc r5 = dijkstra_heap_indeks(s, t);
            Sonuc r2 = r1;
            if (dizi_calisti) r2 = dijkstra_dizi(s, t);

            t_heap += r1.ms; t_hidx += r5.ms; t_bf += r3.ms; t_bfs += r4.ms; bf_tur += tur;
            if (dizi_calisti) t_dizi += r2.ms;
            if (r1.mesafe == r3.mesafe && r1.mesafe == r2.mesafe && r1.mesafe == r5.mesafe) dogru++;
            if (r1.mesafe != INF) {
                ulasan++;
                opt_toplam += r1.mesafe; bfs_toplam += r4.mesafe;
                opt_adim += r1.adim; bfs_adim += r4.adim;
            }
        }
        double bfs_fark = opt_toplam ? 100.0 * (bfs_toplam - opt_toplam) / opt_toplam : 0;
        double adim_fark = ulasan ? (double)(opt_adim - bfs_adim) / ulasan : 0;

        aramalar[b] = arama_karsilastir(2000);
        bellekler[b] = ((double)n * sizeof(Station) + (double)m * sizeof(Edge) + TABLE_SIZE * sizeof(Station*)) / 1024.0;

        char dizi_metin[16];
        if (dizi_calisti) snprintf(dizi_metin, sizeof(dizi_metin), "%.4f", t_dizi / SORGU);
        else snprintf(dizi_metin, sizeof(dizi_metin), "atlandi");
        printf("%7d %8d %6d %12.4f %12.4f %12s %12.4f %10.4f %8.1f %5d/%-2d %10.1f%%\n", n, m, ulasan, t_heap / SORGU, t_hidx / SORGU, dizi_metin,
               t_bf / SORGU, t_bfs / SORGU, (double)bf_tur / SORGU, dogru, SORGU, bfs_fark);

        if (csv) {
            AramaSonuc* a = &aramalar[b];
            fprintf(csv, "%d,%d,%d,%d,%.5f,%.5f,", n, m, SORGU, ulasan, t_heap / SORGU, t_hidx / SORGU);
            if (dizi_calisti) fprintf(csv, "%.5f,", t_dizi / SORGU); else fprintf(csv, ",");
            fprintf(csv, "%.5f,%.5f,%.1f,%d,%.2f,%.2f,%.4f,%.4f,%.4f,%d,%d,%d,%d,%.0f\n", t_bf / SORGU, t_bfs / SORGU,
                    (double)bf_tur / SORGU, dogru, bfs_fark, adim_fark, a->djb2_us, a->toplam_us, a->dogrusal_us,
                    a->djb2_dolu, a->djb2_max, a->toplam_dolu, a->toplam_max, bellekler[b]);
        }
    }

    printf("\nDurak arama - sorgu basina ortalama sure (mikrosaniye, 2000 sorgu)\n");
    printf("%7s %10s %12s %10s %14s %14s %11s\n", "Durak", "djb2 hash", "toplam hash", "Dogrusal", "djb2 kova/max",
           "toplam kova/max", "Bellek(KB)");
    for (int b = 0; b < 5; b++) {
        AramaSonuc* a = &aramalar[b];
        char k1[24], k2[24];
        snprintf(k1, sizeof(k1), "%d/%d", a->djb2_dolu, a->djb2_max);
        snprintf(k2, sizeof(k2), "%d/%d", a->toplam_dolu, a->toplam_max);
        printf("%7d %10.4f %12.4f %10.4f %14s %14s %11.0f\n", boyutlar[b], a->djb2_us, a->toplam_us, a->dogrusal_us, k1, k2,
               bellekler[b]);
    }
    if (csv) {
        fclose(csv);
        printf("\n[SISTEM] Sonuclar performans_sonuclari.csv dosyasina yazildi.\n");
    }
    tabloyu_temizle();
}

void verileri_yukle(void) {
    duraklari_yukle("duraklar.txt");
    baglantilari_yukle("baglantilar.txt");
}

// Hatalı girişte (harf vb.) sonsuz döngüye girmemek için tamponu temizler.
int sayi_oku(int* x) {
    int r = scanf("%d", x);
    if (r == EOF) return 0;
    if (r != 1) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF);
        *x = -1;
    }
    return 1;
}

int main(int argc, char** argv) {
    // Çıktı tamponlamasını kapat: CLion gibi IDE'lerin Run penceresinde stdout terminal değildir,
    // printf çıktısı tamponda bekler ve menü ekrana gelmez.
    setvbuf(stdout, NULL, _IONBF, 0);

    for(int i = 0; i < TABLE_SIZE; i++) durak_tablosu[i] = NULL;

    // Komut satırından: ./main --deney  -> yalnızca performans deneyini çalıştırır
    if (argc > 1 && strcmp(argv[1], "--deney") == 0) {
        performans_deneyi();
        return 0;
    }

    printf(" SEHIR ICI TOPLU TASIMA ANALIZ SISTEMI \n\n");
    verileri_yukle();

    int secim;
    char baslangic[20], hedef[20], sorgu_id[20];

    while (1) {
        printf("\n ISLEM MENUSU \n");
        printf("1. Durak Bilgisi Sorgula (Hash Table & Set)\n");
        printf("2. En Kisa Rotayi Bul (Min-Heap, Dijkstra & Stack)\n");
        printf("3. Baglanti Suresi Guncelle\n");
        printf("4. Durak Sil (Graf Temizligi)\n");
        printf("5. Rota Algoritmalarini Karsilastir (Dijkstra / Dizi Dijkstra / Bellman-Ford / BFS)\n");
        printf("6. Durak Arama Karsilastirmasi (djb2 Hash / Toplam Hash / Dogrusal Arama)\n");
        printf("7. Performans Deneyi (100 - 50.000 durak)\n");
        printf("8. Cikis\n");
        printf("Seciminiz: ");
        if (!sayi_oku(&secim)) break;

        if (secim == 1) {
            printf("Durak ID: "); scanf("%19s", sorgu_id);
            Station* bulunan = durak_bul(sorgu_id);
            if (bulunan != NULL) {
                printf("\nID: %s\nAd: %s\nHash Indeksi: %u\nGeçen Hatlar: ", bulunan->id, bulunan->ad, hash_fonksiyonu(bulunan->id));
                for (int i = 0; i < bulunan->hat_sayisi; i++) printf("%s ", bulunan->gecen_hatlar[i]);
                printf("\n");
            } else printf("Durak bulunamadi!\n");
        }
        else if (secim == 2) {
            printf("Baslangic Durak ID: "); scanf("%19s", baslangic);
            printf("Hedef Durak ID: "); scanf("%19s", hedef);
            Sonuc r = en_kisa_rotayi_bul(baslangic, hedef, 1);
            printf("\n[PERFORMANS] Hesaplama Suresi: %.4f milisaniye\n\n", r.ms);
        }
        else if (secim == 3) {
            char vasita[30]; int yeni_sure;
            printf("Kaynak ID: "); scanf("%19s", baslangic);
            printf("Hedef ID: "); scanf("%19s", hedef);
            printf("Vasita Turu: "); scanf("%29s", vasita);
            printf("Yeni Sure: "); sayi_oku(&yeni_sure);
            baglanti_guncelle(baslangic, hedef, vasita, yeni_sure);
        }
        else if (secim == 4) {
            printf("Silinecek Durak ID: "); scanf("%19s", sorgu_id);
            durak_sil(sorgu_id);
        }
        else if (secim == 5) {
            printf("Baslangic Durak ID: "); scanf("%19s", baslangic);
            printf("Hedef Durak ID: "); scanf("%19s", hedef);
            rota_karsilastir(baslangic, hedef);
        }
        else if (secim == 6) {
            AramaSonuc a = arama_karsilastir(2000);
            printf("\n%d durak, 2000 rastgele sorgu (sorgu basina mikrosaniye)\n", n_dugum);
            printf("%-24s %-12s %10s %12s %12s\n", "Yontem", "Karmasiklik", "Sure(us)", "Dolu kova", "En uzun");
            printf("%-24s %-12s %10.4f %12d %12d\n", "Hash (djb2)", "O(1) ort.", a.djb2_us, a.djb2_dolu, a.djb2_max);
            printf("%-24s %-12s %10.4f %12d %12d\n", "Hash (karakter toplami)", "O(n) pratikte", a.toplam_us, a.toplam_dolu, a.toplam_max);
            printf("%-24s %-12s %10.4f %12s %12s\n", "Dogrusal arama", "O(n)", a.dogrusal_us, "-", "-");
        }
        else if (secim == 7) {
            performans_deneyi();
            printf("\n[SISTEM] Proje verisi yeniden yukleniyor...\n");
            verileri_yukle();
        }
        else if (secim == 8) {
            printf("Sistemden cikiliyor...\n");
            break;
        }
        else printf("Gecersiz secim!\n");
    }
    return 0;
}
