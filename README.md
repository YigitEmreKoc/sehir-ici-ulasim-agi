# sehir-ici-ulasim-agi
duraklar ve baglantilar icin ikişer ayrı txt mevcuttur. duraklar ve baglantilar dosyalarında büyük veri setinde deneme için gereken veriler gercek dosyasında ise projemizde kullanacağımız asıl küçük veriler mevcuttur

## İçerik

- `main.c`: Hash tablosu, yönlü graf, min-heap ve yığın üzerine kurulu toplu taşıma analiz sistemi. En kısa rota şu yöntemlerle bulunur ve karşılaştırılır:
  - Dijkstra (açgözlü): orijinal, indeksli ve dizi tabanlı sürümler
  - Bellman-Ford (dinamik programlama)
  - BFS (en az duraklı rota)
- `RAPOR.md`: Problem tanımı, Big-O zaman/bellek analizi, deney koşulları ve 100–50.000 duraklık performans sonuçları.
- `performans_sonuclari.csv`: `main --deney` komutunun ham ölçümleri.
- `web/`: Aynı mantığın tarayıcıda çalışan arayüzü.

## Çalıştırma

```
gcc -std=c99 -O2 -Wall -o main main.c
./main            # etkileşimli menü
./main --deney    # performans deneyi
```

CLion'da klasörü açmak yeterlidir. `CMakeLists.txt` veri dosyalarını derleme klasörüne kopyalar.
