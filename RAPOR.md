# Şehir İçi Toplu Taşıma Ağı — Proje Raporu

BMT317 Algoritmalar dönem projesi. Bu rapordaki tüm ölçümler `main.exe --deney` komutunun çıktısıdır. Ham sonuçlar `performans_sonuclari.csv` dosyasındadır.

## 1. Problem tanımı

Bir şehirdeki toplu taşıma durakları ve aralarındaki metro, Ankaray, otobüs ve minibüs bağlantıları yönlü, ağırlıklı bir graf olarak modellenir. Kenar ağırlığı seyahat süresidir (dakika). Sistem şunları yapar:

- Durak kimliğiyle durak bilgisini (ad, geçen hatlar) bulur.
- İki durak arasındaki en kısa süreli rotayı, aktarmalarıyla birlikte bulur.
- Bağlantı süresini günceller, durağı ve ona bağlı tüm bağlantıları siler.
- Aynı alt problemleri farklı algoritmalarla çözüp doğruluk, süre, çözüm kalitesi ve ölçeklenebilirlik açısından karşılaştırır.

## 2. Veri yapıları

| Yapı | Kullanım | Not |
|---|---|---|
| Hash tablosu (zincirleme, 50.021 kova) | Durak kimliği → durak kaydı | Kova sayısı asal seçildi. |
| Komşuluk listesi | Her durağın çıkan bağlantıları | Bağlı liste, başa ekleme O(1). |
| Dizi indeksi (CSR) | Bellman-Ford, BFS, indeksli ve dizi Dijkstra | Duraklar 0..n−1 numaralı. i. durağın kenarları `ilk[i] .. ilk[i+1]−1` aralığında. Graf değişmedikçe yeniden kurulmaz. |
| Min-heap | Dijkstra öncelikli kuyruğu | Dizi gerektikçe `realloc` ile büyür. Eski sürümde sabit `heap[100000]` vardı ve büyük graflarda taşabiliyordu. |
| Yığın (stack) | Rotayı hedeften başa geri izleyip doğru sırada yazdırma | LIFO |

## 3. Algoritmalar, tasarım yaklaşımları ve karmaşıklıklar

V: durak sayısı, E: bağlantı sayısı, D: en kısa rotadaki en fazla adım sayısı, k: kimlik uzunluğu.

| Algoritma | Tasarım yaklaşımı | Görevi | Zaman | Ek bellek |
|---|---|---|---|---|
| Dijkstra + Min-Heap (orijinal) | Açgözlü | En kısa süreli rota | O((V+E) log V) + her sorguda O(TABLE_SIZE) sıfırlama | O(V+E) |
| Dijkstra + Min-Heap (indeksli) | Açgözlü | En kısa süreli rota | O((V+E) log V) | O(V+E) |
| Dijkstra (dizi, heap yok) | Açgözlü | En kısa süreli rota | O(V² + E) | O(V) |
| Bellman-Ford | Dinamik programlama | En kısa süreli rota | En kötü O(V·E). Erken durma ile O(D·E). | O(V) |
| BFS | Graf gezinme | En az duraklı rota | O(V+E) | O(V) |
| Hashing (djb2) | Hashing | Durak arama | Ortalama O(k) | O(TABLE_SIZE + V) |
| Hashing (karakter toplamı, eski) | Hashing | Durak arama | Pratikte O(V) (bkz. 6.3) | O(TABLE_SIZE + V) |
| Doğrusal arama | Arama | Durak arama | O(V) | O(1) |
| Yığınla rota çıkarma | — | Rota yazdırma | O(D) | O(D) |
| Durak silme | — | Graf temizliği | O(TABLE_SIZE + V + E) | O(1) |

Kullanılan tasarım yaklaşımları şunlardır: açgözlü (Dijkstra), dinamik programlama (Bellman-Ford), graf gezinme (BFS), hashing ve arama.

### 3.1 Neden bu yöntemler

- **Dijkstra (açgözlü).** Her adımda kuyruktaki en küçük mesafeli durak kesinleştirilir. Kenar ağırlıkları negatif olmadığından bu açgözlü seçim optimaldir. Program bu yüzden negatif süre girişini reddeder.
- **Bellman-Ford (dinamik programlama).** Alt problem d_k(v), yani en fazla k bağlantı kullanarak v'ye en kısa süredir:
  `d_k(v) = min( d_{k-1}(v), min_{(u,v)∈E} d_{k-1}(u) + w(u,v) )`.
  En kısa yol en fazla V−1 kenarlı olduğundan V−1 tur yeterlidir. Bir turda hiçbir değer değişmezse algoritma erken durur. V. turda hâlâ iyileşme olursa negatif döngü vardır. Bellman-Ford, Dijkstra'nın sonucunu bağımsız bir yöntemle doğrulamak için kullanılır.
- **Dizi tabanlı Dijkstra.** Aynı açgözlü algoritmanın öncelikli kuyruk olmadan çalışan sürümüdür. Min-heap'in getirdiği kazancı ölçmek için eklendi.
- **İndeksli Dijkstra.** Orijinal Dijkstra her kenarda string hash hesaplıyor, `strcpy` yapıyor ve her sorguda 50.021 kovalık tabloyu sıfırlıyor. İndeksli sürüm aynı algoritmayı tamsayı dizileriyle çalıştırır. Böylece algoritmalar eşit koşulda karşılaştırılır.
- **BFS.** Süreleri yok sayıp en az bağlantılı rotayı bulur. Bu, süre açısından optimal olmayan bir yaklaşımdır. Optimal rotaya uzaklığı "çözüm kalitesi" olarak raporlanır.

## 4. Aynı problemin farklı yöntemlerle çözümü

| Alt problem | Yöntemler |
|---|---|
| İki durak arası en kısa süreli rota | Dijkstra + heap (orijinal), Dijkstra + heap (indeksli), Dijkstra (dizi), Bellman-Ford. BFS ise süre yerine durak sayısını en aza indirir. |
| Kimlikle durak bulma | djb2 hash, karakter toplamı hash, doğrusal arama |

Program menüsünde bu iki karşılaştırma 5. ve 6. seçenektir. Örnek çıktı (gerçek Ankara verisi, D1 → D5):

```
Yontem                       Karmasiklik    Sure(dk)   Adim   Aktarma        Islem    Hesap(ms)
Dijkstra + Min-Heap (orj.)   O((V+E)logV)         25      4         2            5       0.0988
Dijkstra + Min-Heap (indeks) O((V+E)logV)         25      4         2            5       0.0011
Dijkstra (dizi)              O(V^2+E)             25      4         2           30       0.0007
Bellman-Ford (DP)            O(V*E)               25      4         2           10       0.0004
BFS (en az durak)            O(V+E)               34      4         2            5       0.0005

Dogruluk: Uc Dijkstra surumu ve Bellman-Ford ayni sureyi verdi.
Cozum kalitesi: BFS rotasi optimal rotadan 9 dk (%36.0) daha uzun, 0 adim daha kisa.
```

BFS, Dikimevi–Kızılay arasında aynı adım sayısıyla 15 dakikalık Otobüs 297'yi seçti. Dijkstra ise 6 dakikalık Ankaray'ı seçti.

## 5. Test verileri ve deney koşulları

| Koşul | Değer |
|---|---|
| İşlemci / bellek | AMD Ryzen 7 7840HS, 31 GB RAM |
| İşletim sistemi | Windows 11 Pro |
| Derleyici | GCC 13.1.0 (CLion ile gelen MinGW), `-std=c99 -O2` |
| Zaman ölçümü | `QueryPerformanceCounter` (Windows). `clock()` Windows'ta yaklaşık 1 ms çözünürlüklü olduğu için kullanılmadı. |
| Veri boyutları | 100, 1.000, 5.000, 10.000 ve 50.000 durak |
| Bağlantı sayısı | 3 × durak sayısı (projedeki `baglantilar.txt` ile aynı oran) |
| Bağlantı üretimi | Rastgele kaynak ve hedef (kendine bağlantı yok), süre 5–45 dk, 6 vasıta türü |
| Rastgelelik | xorshift32, her boyut için sabit tohum (42 + n). Deney tekrarlanabilir. |
| Rota sorgusu | Her boyutta 20 rastgele başlangıç/hedef çifti. Tüm yöntemler aynı çiftleri çözer. |
| Arama sorgusu | Her boyutta 2.000 rastgele var olan kimlik |
| Atlanan ölçüm | Dizi Dijkstra 50.000 durakta çalıştırılmadı. O(V²) olduğundan sorgu başına saniyeler sürer. |
| Küçük gerçek veri | `gercek` dosyası: 5 durak, 5 bağlantı (Mamak Balkiraz – Ulus) |

Not: Aynı makinede ardışık çalıştırmalarda süreler %30–50 kadar oynayabilir. Örneğin dizi Dijkstra 10.000 durakta bir çalıştırmada 42,2 ms, diğerinde 22,6 ms ölçüldü. Yöntemlerin sıralaması değişmedi.

## 6. Sonuçlar

### 6.1 Rota algoritmaları — sorgu başına ortalama süre (ms)

| Durak | Bağlantı | Ulaşılabilir sorgu | Dijkstra heap (orij.) | Dijkstra heap (indeksli) | Dijkstra (dizi) | Bellman-Ford | BFS | BF ort. tur | Doğru sonuç | BFS süre farkı |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 100 | 300 | 18 | 0,0485 | **0,0037** | 0,0086 | 0,0047 | 0,0011 | 5,8 | 20/20 | %18,1 |
| 1.000 | 3.000 | 16 | 0,2077 | **0,0265** | 0,3324 | 0,0513 | 0,0055 | 7,7 | 20/20 | %23,6 |
| 5.000 | 15.000 | 19 | 1,2347 | **0,1557** | 7,6555 | 0,2576 | 0,0403 | 10,2 | 20/20 | %10,4 |
| 10.000 | 30.000 | 18 | 1,8444 | **0,2568** | 22,5952 | 0,5698 | 0,0647 | 11,8 | 20/20 | %14,6 |
| 50.000 | 150.000 | 18 | 16,2552 | **1,9178** | atlandı | 3,3930 | 0,3801 | 14,5 | 20/20 | %14,5 |

BFS en hızlı yöntemdir, ama süre açısından optimal sonuç vermez. Kalın değerler, optimal sonuç veren yöntemlerin en hızlısıdır.

### 6.2 Durak arama — sorgu başına ortalama süre (mikrosaniye)

| Durak | djb2 hash | Karakter toplamı hash | Doğrusal arama | djb2 dolu kova / en uzun zincir | Toplam hash dolu kova / en uzun zincir | Graf belleği |
|---:|---:|---:|---:|---:|---:|---:|
| 100 | 0,0110 | 0,0366 | 0,3313 | 100 / 1 | 28 / 9 | 445 KB |
| 1.000 | 0,0067 | 0,1163 | 2,0602 | 1.000 / 1 | 55 / 70 | 930 KB |
| 5.000 | 0,0123 | 0,5152 | 6,6179 | 5.000 / 1 | 85 / 296 | 3.086 KB |
| 10.000 | 0,0119 | 1,3265 | 12,7288 | 9.874 / 2 | 91 / 615 | 5.781 KB |
| 50.000 | 0,0313 | 18,1814 | 99,6806 | 33.651 / 5 | 130 / 2.623 | 27.344 KB |

### 6.3 Analiz

**Doğruluk.** Tüm boyutlarda 100 sorgunun hepsinde dört kesin yöntem (üç Dijkstra sürümü ve Bellman-Ford) aynı toplam süreyi buldu. Ulaşılamayan çiftlerde de hepsi aynı şekilde "bağlantı yok" sonucunu verdi. Güncelleme ve silme işlemlerinden sonra da sonuçlar tutarlı kaldı: D2–D3 Ankaray süresi 20 dk yapılınca hepsi 34 dk'lık Otobüs 297 rotasına geçti, D3 silinince hepsi "bağlantı bulunamadı" dedi.

**Ölçeklenebilirlik.**
- İndeksli heap Dijkstra 100'den 50.000 durağa (500 kat) çıkınca 0,0037 ms'den 1,92 ms'ye (yaklaşık 520 kat) yükseldi. Bu, O((V+E) log V) beklentisiyle uyumludur.
- Dizi Dijkstra 1.000'den 10.000 durağa (10 kat) çıkınca 0,33 ms'den 22,6 ms'ye (yaklaşık 68 kat) yükseldi. Bu ikinci dereceden büyümedir. Beklenen 100 kattan düşük çıkması, algoritmanın hedefe ulaşınca durmasındandır.
- Bellman-Ford teorik olarak O(V·E) olsa da erken durma sayesinde ortalama yalnızca 6–15 turda yakınsadı (V−1 = 49.999 tur yerine). Rastgele ağda en kısa rotalar az adımlı olduğu için pratikte O(D·E) gibi davrandı. Bu yüzden orijinal Dijkstra'dan bile hızlı çıktı. Uzun bir hat gibi derinliği büyük bir ağda bu avantaj kaybolur.

**Uygulama etkisi.** Orijinal ve indeksli Dijkstra aynı algoritma olduğu halde orijinal sürüm 7–13 kat yavaştır. Fark üç kaynaktan gelir:
- Her sorguda 50.021 kovalık tablonun sıfırlanması. 100 durakta sürenin büyük kısmı budur.
- Her kenarda kimlik string'inin hash'lenip aranması.
- Heap'e ve duraklara `strcpy` ile kimlik kopyalanması.

Teorik karmaşıklık aynı olsa da sabit çarpanlar ve önbellek dostu veri düzeni sonucu belirgin biçimde değiştirir.

**Çözüm kalitesi.** BFS en az bağlantılı rotayı indeksli Dijkstra'dan 3–5 kat hızlı bulur. Ama bulduğu rotalar optimal süreden ortalama %10–24 daha uzundur. Rota başına yaklaşık 0,4–1,3 daha az durak içerir. Yolcu "en az aktarma ve durak" istiyorsa BFS, "en kısa süre" istiyorsa Dijkstra uygundur.

**Hash fonksiyonu.** Eski `hash_fonksiyonu` karakter kodlarını topluyordu. "D1" ile "D50000" arasındaki tüm kimlikler yalnızca yaklaşık 117–360 aralığına düştüğü için 50.000 durakta tablonun yalnızca 130 kovası doldu ve en uzun zincir 2.623 durak oldu. Sıra bilgisi de kayboluyordu ("D12" ile "D21" aynı kovaya düşer). djb2 (h = h·33 + c) ile 33.651 kova doldu ve en uzun zincir 5'e indi. Arama 50.000 durakta 18,18 µs'den 0,031 µs'ye düştü, yani yaklaşık 580 kat hızlandı. Doğrusal arama 99,7 µs ile en yavaş yöntemdir. Eski hash büyük veride doğrusal aramaya yaklaşıyordu.

**Bellek.** 50.000 durak ve 150.000 bağlantıda graf yaklaşık 27 MB tutar. Bunun dağılımı:
- Durak kayıtları: 50.000 × 360 B ≈ 17,2 MB. Bu kaydın 200 baytı `gecen_hatlar[10][20]` dizisidir.
- Bağlantılar: 150.000 × 64 B ≈ 9,2 MB.
- Tablo: 50.021 × 8 B ≈ 0,4 MB.

Algoritmaların ek belleği O(V) veya O(V+E)'dir. İndeksli Dijkstra'nın heap'i en fazla E+1 eleman tutar.

## 7. Koddaki düzeltmeler

- Hash fonksiyonu djb2 ile değiştirildi. Eski fonksiyon karşılaştırma için `hash_toplam` adıyla duruyor. Tablo boyutu 50.021'e (asal) çıkarıldı.
- Min-heap sabit `heap[100000]` yerine gerektikçe büyüyen dizi oldu.
- `strcpy` yerine sınırlı `strncpy`/`snprintf` kullanıldı. Uzun durak adları artık taşma yapmaz.
- Menüde harf girilince oluşan sonsuz döngü giderildi. `scanf` girişleri uzunluk sınırlı.
- Negatif veya sıfır süre güncellemesi reddedilir, çünkü Dijkstra negatif olmayan ağırlık ister.
- Dosya açılamazsa uyarı verilir.

## 8. Çalıştırma

```
gcc -std=c99 -O2 -Wall -o main main.c
./main            # etkileşimli menü (duraklar.txt ve baglantilar.txt aynı klasörde olmalı)
./main --deney    # yalnızca performans deneyi, performans_sonuclari.csv yazar
```

CLion'da proje klasörünü açın. `CMakeLists.txt` veri dosyalarını derleme klasörüne kopyalar.

Menü seçenekleri:

1. Durak bilgisi sorgula (hash tablosu)
2. En kısa rotayı bul (Dijkstra + min-heap + yığın)
3. Bağlantı süresini güncelle
4. Durak sil
5. Rota algoritmalarını karşılaştır
6. Durak arama karşılaştırması
7. Performans deneyi
8. Çıkış
