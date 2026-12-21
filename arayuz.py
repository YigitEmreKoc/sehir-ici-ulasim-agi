"""
Şehir İçi Toplu Taşıma Ağı — Masaüstü Arayüzü (Python + Tkinter)

main.c'deki veri yapıları ve algoritmalar burada Python ile aynen kurulur:
  - Zincirlemeli hash tablosu (djb2, TABLE_SIZE = 50021) + karşılaştırma için karakter toplamı hash'i
  - Komşuluk listeli yönlü graf
  - Kendi ikili min-heap'imiz ile Dijkstra, dizi tabanlı Dijkstra O(V^2), Bellman-Ford, BFS

Çalıştırma:  python arayuz.py   (ek kütüphane gerekmez)
Veri dosyaları (duraklar.txt, baglantilar.txt, performans_sonuclari.csv) bu dosyayla aynı klasörde olmalı.
"""

import csv
import os
import random
import time
import tkinter as tk
from collections import deque
from tkinter import messagebox, ttk

TABLE_SIZE = 50021
INF = float("inf")
KLASOR = os.path.dirname(os.path.abspath(__file__))

# Gerçek Ankara verisi (projedeki "gercek" dosyasıyla aynı)
GERCEK_DURAKLAR = "D1,Mamak Balkiraz\nD2,Dikimevi\nD3,Kizilay\nD4,Sihhiye\nD5,Ulus"
GERCEK_BAGLANTILAR = (
    "D1,D2,12,Otobus_220\nD2,D3,6,Ankaray\nD2,D3,15,Otobus_297\nD3,D4,3,Metro_M1\nD4,D5,4,Metro_M1"
)

HAT_RENK = {
    "Metro_M1": ("M1", "#e4002b"),
    "Metro_M4": ("M4", "#00a19a"),
    "Ankaray": ("Ankaray", "#0071e3"),
    "Otobus_220": ("Otobüs 220", "#f08300"),
    "Otobus_297": ("Otobüs 297", "#8e44ad"),
    "Minibus": ("Minibüs", "#c49a00"),
}


def hat_bilgi(vasita):
    return HAT_RENK.get(vasita, (vasita.replace("_", " "), "#6e6e73"))


# ---------------------------------------------------------------------------
# 1. HASH FONKSİYONLARI
# ---------------------------------------------------------------------------
def hash_djb2(anahtar):
    """h = h * 33 + c. C'deki unsigned long (Windows'ta 32 bit) ile aynı sonuç için 32 bite kırpılır."""
    h = 5381
    for c in anahtar.encode("utf-8"):
        h = (h * 33 + c) & 0xFFFFFFFF
    return h % TABLE_SIZE


def hash_toplam(anahtar):
    """Eski fonksiyon: karakter kodlarını toplar. Karşılaştırma için tutuluyor."""
    return sum(anahtar.encode("utf-8")) % TABLE_SIZE


# ---------------------------------------------------------------------------
# 2. VERİ YAPILARI
# ---------------------------------------------------------------------------
class Kenar:
    __slots__ = ("hedef", "sure", "vasita")

    def __init__(self, hedef, sure, vasita):
        self.hedef = hedef
        self.sure = sure
        self.vasita = vasita


class Durak:
    __slots__ = ("id", "ad", "hatlar", "komsular", "idx")

    def __init__(self, durak_id, ad):
        self.id = durak_id
        self.ad = ad
        self.hatlar = []      # en fazla 10 hat (C'deki gecen_hatlar[10])
        self.komsular = []    # giden kenarlar
        self.idx = -1         # dizi tabanlı algoritmalar için sıra numarası


class HashTablosu:
    """Zincirlemeli (chaining) hash tablosu. Her kova bir listedir."""

    def __init__(self, hash_fn=hash_djb2):
        self.hash_fn = hash_fn
        self.kovalar = [None] * TABLE_SIZE
        self.boyut = 0

    def ekle(self, durak):
        i = self.hash_fn(durak.id)
        if self.kovalar[i] is None:
            self.kovalar[i] = []
        self.kovalar[i].append(durak)
        self.boyut += 1

    def bul(self, durak_id):
        kova = self.kovalar[self.hash_fn(durak_id)]
        if kova:
            for d in kova:
                if d.id == durak_id:
                    return d
        return None

    def bul_adimli(self, durak_id):
        """Bulunan durak ve yapılan karşılaştırma sayısı."""
        kova = self.kovalar[self.hash_fn(durak_id)]
        adim = 0
        if kova:
            for d in kova:
                adim += 1
                if d.id == durak_id:
                    return d, adim
        return None, adim

    def sil(self, durak_id):
        i = self.hash_fn(durak_id)
        kova = self.kovalar[i]
        if kova:
            for k, d in enumerate(kova):
                if d.id == durak_id:
                    del kova[k]
                    if not kova:
                        self.kovalar[i] = None
                    self.boyut -= 1
                    return True
        return False

    def __iter__(self):
        for kova in self.kovalar:
            if kova:
                yield from kova

    def istatistik(self):
        dolu = sum(1 for k in self.kovalar if k)
        en_uzun = max((len(k) for k in self.kovalar if k), default=0)
        return dolu, en_uzun


class MinHeap:
    """İkili min-heap (öncelikli kuyruk). Elemanlar (mesafe, durak_id)."""

    def __init__(self):
        self.a = []

    def __len__(self):
        return len(self.a)

    def ekle(self, mesafe, anahtar):
        a = self.a
        a.append((mesafe, anahtar))
        i = len(a) - 1
        while i > 0:
            p = (i - 1) // 2
            if a[p][0] <= a[i][0]:
                break
            a[p], a[i] = a[i], a[p]
            i = p

    def cikar(self):
        a = self.a
        en_kucuk = a[0]
        son = a.pop()
        if a:
            a[0] = son
            i, n = 0, len(a)
            while True:
                sol, sag, k = 2 * i + 1, 2 * i + 2, i
                if sol < n and a[sol][0] < a[k][0]:
                    k = sol
                if sag < n and a[sag][0] < a[k][0]:
                    k = sag
                if k == i:
                    break
                a[i], a[k] = a[k], a[i]
                i = k
        return en_kucuk


class Ag:
    """Durakları hash tablosunda, bağlantıları komşuluk listesinde tutan yönlü graf."""

    def __init__(self):
        self.tablo = HashTablosu()

    # --- yükleme -----------------------------------------------------------
    def yukle(self, durak_metni, baglanti_metni):
        self.tablo = HashTablosu()
        for satir in durak_metni.splitlines():
            p = [x.strip() for x in satir.split(",")]
            if len(p) >= 2 and p[0] and p[1]:
                self.durak_ekle(p[0], p[1])
        for satir in baglanti_metni.splitlines():
            p = [x.strip() for x in satir.split(",")]
            if len(p) >= 4 and p[2].lstrip("-").isdigit():
                self.baglanti_ekle(p[0], p[1], int(p[2]), p[3])

    def durak_ekle(self, durak_id, ad):
        self.tablo.ekle(Durak(durak_id, ad))

    def bul(self, durak_id):
        return self.tablo.bul(durak_id)

    def _hat_ekle(self, durak, hat):
        if durak and len(durak.hatlar) < 10 and hat not in durak.hatlar:
            durak.hatlar.append(hat)

    def baglanti_ekle(self, kaynak_id, hedef_id, sure, vasita):
        k, h = self.bul(kaynak_id), self.bul(hedef_id)
        if k and h:
            k.komsular.insert(0, Kenar(hedef_id, sure, vasita))  # C'deki gibi başa ekle
            self._hat_ekle(k, vasita)
            self._hat_ekle(h, vasita)

    # --- güncelleme / silme -------------------------------------------------
    def baglanti_guncelle(self, kaynak_id, hedef_id, vasita, yeni_sure):
        k = self.bul(kaynak_id)
        if k is None:
            return "Kaynak durak bulunamadı."
        if yeni_sure <= 0:
            return "Süre pozitif olmalı (Dijkstra negatif olmayan ağırlık ister)."
        for e in k.komsular:
            if e.hedef == hedef_id and e.vasita == vasita:
                e.sure = yeni_sure
                return None
        return "Bağlantı bulunamadı."

    def durak_sil(self, durak_id):
        if self.bul(durak_id) is None:
            return False
        for d in self.tablo:  # gelen kenarları temizle: O(V + E)
            d.komsular = [e for e in d.komsular if e.hedef != durak_id]
        self.tablo.sil(durak_id)
        return True

    def duraklar(self):
        return list(self.tablo)

    def kenar_sayisi(self):
        return sum(len(d.komsular) for d in self.tablo)

    def gelen_sayisi(self, durak_id):
        return sum(1 for d in self.tablo for e in d.komsular if e.hedef == durak_id)


# ---------------------------------------------------------------------------
# 3. ALGORİTMALAR — hepsi aynı biçimde sonuç döndürür
# ---------------------------------------------------------------------------
def _sonuc(ad, toplam, yol, ms, ek=""):
    return {"yontem": ad, "sure": toplam, "yol": yol, "ms": ms, "ek": ek}


def _yolu_kur(onceki, kaynak, hedef):
    """onceki[v] = (u, kenar). Hedeften geriye yürür, yığın gibi ters çevirir."""
    if hedef != kaynak and hedef not in onceki:
        return None
    adimlar = []
    v = hedef
    while v != kaynak:
        u, e = onceki[v]
        adimlar.append((u, v, e.sure, e.vasita))
        v = u
    adimlar.reverse()
    return adimlar


def dijkstra_heap(ag, s, t):
    """Kendi min-heap'imizle Dijkstra. O((V + E) log V)"""
    t0 = time.perf_counter()
    mesafe = {s: 0}
    onceki = {}
    kesin = set()
    heap = MinHeap()
    heap.ekle(0, s)
    while len(heap):
        d, u = heap.cikar()
        if u in kesin:
            continue
        kesin.add(u)
        if u == t:
            break
        durak = ag.bul(u)
        for e in durak.komsular:
            yeni = d + e.sure
            if yeni < mesafe.get(e.hedef, INF):
                mesafe[e.hedef] = yeni
                onceki[e.hedef] = (u, e)
                heap.ekle(yeni, e.hedef)
    ms = (time.perf_counter() - t0) * 1000
    yol = _yolu_kur(onceki, s, t)
    return _sonuc("Dijkstra (min-heap)", mesafe.get(t) if yol is not None else None, yol, ms,
                  f"{len(kesin)} durak kesinleşti")


def dijkstra_dizi(ag, s, t, sinir=3000):
    """Heap yerine her adımda en küçüğü dizide arar. O(V^2)"""
    duraklar = ag.duraklar()
    n = len(duraklar)
    if n > sinir:
        return _sonuc("Dijkstra (dizi, O(V²))", None, None, None,
                      f"{n} durakta Python'da çok yavaş; C sonuçlarına bakın")
    t0 = time.perf_counter()
    idx = {d.id: i for i, d in enumerate(duraklar)}
    mesafe = [INF] * n
    gezildi = [False] * n
    onceki = {}
    mesafe[idx[s]] = 0
    for _ in range(n):
        u, en = -1, INF
        for i in range(n):
            if not gezildi[i] and mesafe[i] < en:
                u, en = i, mesafe[i]
        if u == -1:
            break
        gezildi[u] = True
        if duraklar[u].id == t:
            break
        for e in duraklar[u].komsular:
            v = idx[e.hedef]
            if en + e.sure < mesafe[v]:
                mesafe[v] = en + e.sure
                onceki[e.hedef] = (duraklar[u].id, e)
    ms = (time.perf_counter() - t0) * 1000
    yol = _yolu_kur(onceki, s, t)
    return _sonuc("Dijkstra (dizi, O(V²))", mesafe[idx[t]] if yol is not None else None, yol, ms)


def bellman_ford(ag, s, t):
    """Dinamik programlama: her turda tüm kenarları gevşet. Değişiklik yoksa erken dur. O(V·E)"""
    t0 = time.perf_counter()
    kenarlar = [(d.id, e) for d in ag.tablo for e in d.komsular]
    n = ag.tablo.boyut
    mesafe = {s: 0}
    onceki = {}
    tur = 0
    for tur in range(1, n):
        degisti = False
        for u, e in kenarlar:
            du = mesafe.get(u)
            if du is not None and du + e.sure < mesafe.get(e.hedef, INF):
                mesafe[e.hedef] = du + e.sure
                onceki[e.hedef] = (u, e)
                degisti = True
        if not degisti:
            break
    negatif = any(
        mesafe.get(u) is not None and mesafe[u] + e.sure < mesafe.get(e.hedef, INF) for u, e in kenarlar
    )
    ms = (time.perf_counter() - t0) * 1000
    yol = _yolu_kur(onceki, s, t)
    ek = f"{tur} turda yakınsadı" + (" — NEGATİF ÇEVRİM!" if negatif else "")
    return _sonuc("Bellman-Ford", mesafe.get(t) if yol is not None else None, yol, ms, ek)


def bfs_en_az_durak(ag, s, t):
    """Süreye bakmaz, en az durak sayısını bulur. O(V + E)"""
    t0 = time.perf_counter()
    onceki = {}
    goruldu = {s}
    kuyruk = deque([s])
    while kuyruk:
        u = kuyruk.popleft()
        if u == t:
            break
        for e in ag.bul(u).komsular:
            if e.hedef not in goruldu:
                goruldu.add(e.hedef)
                onceki[e.hedef] = (u, e)
                kuyruk.append(e.hedef)
    ms = (time.perf_counter() - t0) * 1000
    yol = _yolu_kur(onceki, s, t)
    toplam = sum(a[2] for a in yol) if yol is not None else None
    return _sonuc("BFS (en az durak)", toplam, yol, ms, "süreyi değil durak sayısını küçültür")


YONTEMLER = {
    "Dijkstra (min-heap)": dijkstra_heap,
    "Dijkstra (dizi, O(V²))": dijkstra_dizi,
    "Bellman-Ford": bellman_ford,
    "BFS (en az durak)": bfs_en_az_durak,
}


def aktarma_sayisi(yol):
    return sum(1 for i in range(1, len(yol)) if yol[i][3] != yol[i - 1][3])


# ---------------------------------------------------------------------------
# 4. ARAYÜZ
# ---------------------------------------------------------------------------
ARKA = "#f5f5f7"
KART = "#ffffff"
YAZI = "#1d1d1f"
SOLUK = "#6e6e73"
VURGU = "#0071e3"
CIZGI = "#d2d2d7"


class Uygulama(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("Şehir İçi Toplu Taşıma Ağı")
        self.geometry("1280x800")
        self.minsize(1050, 650)
        self.configure(bg=ARKA)
        self.ag = Ag()
        self.veri_seti = tk.StringVar(value="gercek")
        self.son_rota = None
        self._stil()
        self._kur()
        self.veri_yukle()

    # --- görünüm ------------------------------------------------------------
    def _stil(self):
        s = ttk.Style(self)
        s.theme_use("clam")
        f = ("Segoe UI", 10)
        s.configure(".", background=ARKA, foreground=YAZI, font=f)
        s.configure("Kart.TFrame", background=KART)
        s.configure("Kart.TLabel", background=KART)
        s.configure("Soluk.TLabel", background=KART, foreground=SOLUK, font=("Segoe UI", 9))
        s.configure("Baslik.TLabel", background=ARKA, font=("Segoe UI Semibold", 17))
        s.configure("AltBaslik.TLabel", background=KART, font=("Segoe UI Semibold", 11))
        s.configure("Buyuk.TLabel", background=KART, font=("Segoe UI Semibold", 26), foreground=YAZI)
        s.configure("TNotebook", background=ARKA, borderwidth=0)
        s.configure("TNotebook.Tab", padding=(14, 6), font=("Segoe UI", 10))
        s.map("TNotebook.Tab", background=[("selected", KART)], foreground=[("selected", VURGU)])
        s.configure("Ana.TButton", background=VURGU, foreground="white", borderwidth=0,
                    padding=(12, 7), font=("Segoe UI Semibold", 10))
        s.map("Ana.TButton", background=[("active", "#0077ed"), ("pressed", "#006edb")])
        s.configure("TButton", padding=(10, 6))
        s.configure("Treeview", rowheight=24, background=KART, fieldbackground=KART, borderwidth=0)
        s.configure("Treeview.Heading", font=("Segoe UI Semibold", 9), background="#ececf0")
        s.configure("TRadiobutton", background=ARKA)
        s.configure("Kart.TRadiobutton", background=KART)

    def _kur(self):
        ust = ttk.Frame(self, padding=(18, 12, 18, 6))
        ust.pack(fill="x")
        ttk.Label(ust, text="Şehir İçi Toplu Taşıma Ağı", style="Baslik.TLabel").pack(side="left")
        ttk.Radiobutton(ust, text="Büyük veri (10.000 durak)", value="buyuk",
                        variable=self.veri_seti, command=self.veri_yukle).pack(side="right")
        ttk.Radiobutton(ust, text="Gerçek Ankara verisi (5 durak)", value="gercek",
                        variable=self.veri_seti, command=self.veri_yukle).pack(side="right", padx=12)
        self.durum = ttk.Label(ust, foreground=SOLUK)
        self.durum.pack(side="right", padx=18)

        govde = ttk.Frame(self, padding=(18, 6, 18, 18))
        govde.pack(fill="both", expand=True)
        govde.columnconfigure(1, weight=1)
        govde.rowconfigure(0, weight=1)

        self.sekmeler = ttk.Notebook(govde, width=430)
        self.sekmeler.grid(row=0, column=0, sticky="ns")
        self._sekme_rota()
        self._sekme_karsilastir()
        self._sekme_durak()
        self._sekme_duzenle()
        self._sekme_c()

        sag = tk.Frame(govde, bg=KART, highlightthickness=1, highlightbackground=CIZGI)
        sag.grid(row=0, column=1, sticky="nsew", padx=(16, 0))
        self.harita = tk.Canvas(sag, bg=KART, highlightthickness=0)
        self.harita.pack(fill="both", expand=True)
        self.harita.bind("<Configure>", lambda e: self.ciz())

    def _kart(self, ust, **pack):
        f = ttk.Frame(ust, style="Kart.TFrame", padding=14)
        f.pack(fill="x", **pack)
        return f

    def _durak_secici(self, ust, etiket):
        ttk.Label(ust, text=etiket, style="Soluk.TLabel").pack(anchor="w")
        cb = ttk.Combobox(ust, height=15)
        cb.pack(fill="x", pady=(2, 8))
        self.seciciler.append(cb)
        return cb

    @staticmethod
    def _id(secici):
        return secici.get().split(" ")[0].strip()

    # --- sekme: rota ----------------------------------------------------------
    def _sekme_rota(self):
        self.seciciler = []
        sekme = ttk.Frame(self.sekmeler, style="Kart.TFrame")
        self.sekmeler.add(sekme, text="Rota")
        k = self._kart(sekme)
        self.r_bas = self._durak_secici(k, "Nereden")
        self.r_hedef = self._durak_secici(k, "Nereye")
        ttk.Label(k, text="Yöntem", style="Soluk.TLabel").pack(anchor="w")
        self.r_yontem = ttk.Combobox(k, values=list(YONTEMLER), state="readonly")
        self.r_yontem.current(0)
        self.r_yontem.pack(fill="x", pady=(2, 10))
        ttk.Button(k, text="Rotayı bul", style="Ana.TButton", command=self.rota_bul).pack(fill="x")

        s = self._kart(sekme)
        self.r_sure = ttk.Label(s, text="—", style="Buyuk.TLabel")
        self.r_sure.pack(anchor="w")
        self.r_ozet = ttk.Label(s, text="Bir başlangıç ve hedef seçin.", style="Soluk.TLabel",
                                wraplength=380, justify="left")
        self.r_ozet.pack(anchor="w", pady=(0, 8))
        self.r_tablo = self._tablo(s, ("nereden", "nereye", "hat", "dk"),
                                   ("Nereden", "Nereye", "Hat", "Dk"), (110, 110, 110, 50), 10)

    def _tablo(self, ust, kolonlar, basliklar, genislikler, yukseklik):
        cerceve = ttk.Frame(ust, style="Kart.TFrame")
        cerceve.pack(fill="both", expand=True)
        t = ttk.Treeview(cerceve, columns=kolonlar, show="headings", height=yukseklik)
        for c, b, g in zip(kolonlar, basliklar, genislikler):
            t.heading(c, text=b)
            t.column(c, width=g, anchor="w")
        kay = ttk.Scrollbar(cerceve, orient="vertical", command=t.yview)
        t.configure(yscrollcommand=kay.set)
        t.pack(side="left", fill="both", expand=True)
        kay.pack(side="right", fill="y")
        return t

    def rota_bul(self):
        s, t = self._id(self.r_bas), self._id(self.r_hedef)
        if not self._dogrula(s, t):
            return
        r = YONTEMLER[self.r_yontem.get()](self.ag, s, t)
        self.r_tablo.delete(*self.r_tablo.get_children())
        if r["ms"] is None:
            self.r_sure.config(text="—")
            self.r_ozet.config(text=r["ek"])
            return
        if r["yol"] is None:
            self.r_sure.config(text="Ulaşılamıyor")
            self.r_ozet.config(text=f"{s} → {t} arasında bağlantı yok. ({r['ms']:.2f} ms)")
            self.son_rota = None
        else:
            yol = r["yol"]
            self.r_sure.config(text=f"{r['sure']} dk")
            self.r_ozet.config(text=(
                f"{len(yol) + 1} durak · {aktarma_sayisi(yol)} aktarma · {r['yontem']} "
                f"· {r['ms']:.2f} ms" + (f"\n{r['ek']}" if r["ek"] else "")))
            for u, v, dk, hat in yol:
                self.r_tablo.insert("", "end", values=(self.ag.bul(u).ad, self.ag.bul(v).ad, hat_bilgi(hat)[0], dk))
            self.son_rota = yol
        self.ciz()

    def _ad(self, durak_id):
        d = self.ag.bul(durak_id)
        return f"{durak_id} {d.ad}" if d else durak_id

    def _dogrula(self, *idler):
        for i in idler:
            if not i or self.ag.bul(i) is None:
                messagebox.showwarning("Durak bulunamadı", f"'{i}' kimlikli durak yok.")
                return False
        return True

    # --- sekme: karşılaştırma -------------------------------------------------
    def _sekme_karsilastir(self):
        sekme = ttk.Frame(self.sekmeler, style="Kart.TFrame")
        self.sekmeler.add(sekme, text="Analiz")
        k = self._kart(sekme)
        ttk.Label(k, text="Rota yöntemleri", style="AltBaslik.TLabel").pack(anchor="w")
        ttk.Label(k, text="Rota sekmesindeki başlangıç ve hedefle 4 yöntemi çalıştırır.",
                  style="Soluk.TLabel").pack(anchor="w", pady=(0, 8))
        ttk.Button(k, text="Yöntemleri karşılaştır", style="Ana.TButton",
                   command=self.yontem_karsilastir).pack(fill="x", pady=(0, 8))
        self.k_tablo = self._tablo(k, ("y", "dk", "durak", "ms", "not"),
                                   ("Yöntem", "Dk", "Durak", "ms", "Not"), (140, 40, 45, 55, 120), 5)

        a = self._kart(sekme, pady=(0, 0))
        ttk.Label(a, text="Durak arama yöntemleri", style="AltBaslik.TLabel").pack(anchor="w")
        ttk.Label(a, text="1000 rastgele kimliği üç yöntemle arar.", style="Soluk.TLabel").pack(
            anchor="w", pady=(0, 8))
        ttk.Button(a, text="Aramaları karşılaştır", command=self.arama_karsilastir).pack(
            fill="x", pady=(0, 8))
        self.a_tablo = self._tablo(a, ("y", "us", "adim", "kova", "zincir"),
                                   ("Yöntem", "µs/arama", "Ort. adım", "Dolu kova", "En uzun"),
                                   (120, 65, 65, 70, 60), 3)

    def yontem_karsilastir(self):
        s, t = self._id(self.r_bas), self._id(self.r_hedef)
        if not self._dogrula(s, t):
            return
        self.k_tablo.delete(*self.k_tablo.get_children())
        sonuclar = [f(self.ag, s, t) for f in YONTEMLER.values()]
        dogru = sonuclar[0]["sure"]
        for r in sonuclar:
            if r["ms"] is None:
                self.k_tablo.insert("", "end", values=(r["yontem"], "—", "—", "atlandı", r["ek"]))
                continue
            durak = len(r["yol"]) + 1 if r["yol"] is not None else "—"
            sure = r["sure"] if r["sure"] is not None else "yok"
            not_ = r["ek"] or ("en kısa ✓" if r["sure"] == dogru else "")
            if r["yontem"].startswith("BFS") and r["sure"] is not None and dogru:
                not_ = "en kısa ✓" if r["sure"] == dogru else f"+%{(r['sure'] - dogru) * 100 / dogru:.0f} süre"
            self.k_tablo.insert("", "end", values=(r["yontem"], sure, durak, f"{r['ms']:.2f}", not_))

    def arama_karsilastir(self):
        duraklar = self.ag.duraklar()
        if not duraklar:
            return
        rnd = random.Random(42)
        hedefler = [rnd.choice(duraklar).id for _ in range(1000)]
        sonuc = []

        t0 = time.perf_counter()
        adim = 0
        for h in hedefler:
            for i, d in enumerate(duraklar, 1):
                if d.id == h:
                    adim += i
                    break
        sonuc.append(("Doğrusal arama", time.perf_counter() - t0, adim, "—", "—"))

        for ad, fn in (("djb2 hash", hash_djb2), ("Karakter toplamı", hash_toplam)):
            tablo = HashTablosu(fn)
            for d in duraklar:
                tablo.ekle(d)
            t0 = time.perf_counter()
            adim = 0
            for h in hedefler:
                adim += tablo.bul_adimli(h)[1]
            dolu, en_uzun = tablo.istatistik()
            sonuc.append((ad, time.perf_counter() - t0, adim, dolu, en_uzun))

        self.a_tablo.delete(*self.a_tablo.get_children())
        for ad, sn, adim, dolu, en_uzun in sonuc:
            self.a_tablo.insert("", "end", values=(ad, f"{sn * 1e6 / len(hedefler):.2f}",
                                                   f"{adim / len(hedefler):.1f}", dolu, en_uzun))

    # --- sekme: durak ---------------------------------------------------------
    def _sekme_durak(self):
        sekme = ttk.Frame(self.sekmeler, style="Kart.TFrame")
        self.sekmeler.add(sekme, text="Durak")
        k = self._kart(sekme)
        self.d_sec = self._durak_secici(k, "Durak")
        ttk.Button(k, text="Bilgileri göster", style="Ana.TButton", command=self.durak_goster).pack(fill="x")
        b = self._kart(sekme)
        self.d_baslik = ttk.Label(b, text="—", style="AltBaslik.TLabel")
        self.d_baslik.pack(anchor="w")
        self.d_bilgi = ttk.Label(b, text="", style="Soluk.TLabel", wraplength=380, justify="left")
        self.d_bilgi.pack(anchor="w", pady=(2, 8))
        self.d_tablo = self._tablo(b, ("hedef", "hat", "dk"), ("Giden bağlantı", "Hat", "Dk"),
                                   (190, 120, 50), 10)

    def durak_goster(self):
        i = self._id(self.d_sec)
        if not self._dogrula(i):
            return
        d = self.ag.bul(i)
        kova = self.ag.tablo.kovalar[hash_djb2(i)]
        self.d_baslik.config(text=f"{d.id} · {d.ad}")
        self.d_bilgi.config(text=(
            f"Hash indeksi (djb2): {hash_djb2(i)}  ·  kovadaki durak: {len(kova)}\n"
            f"Geçen hatlar: {', '.join(hat_bilgi(h)[0] for h in d.hatlar) or '—'}\n"
            f"Giden bağlantı: {len(d.komsular)}  ·  gelen bağlantı: {self.ag.gelen_sayisi(i)}"))
        self.d_tablo.delete(*self.d_tablo.get_children())
        for e in d.komsular:
            self.d_tablo.insert("", "end", values=(self._ad(e.hedef), hat_bilgi(e.vasita)[0], e.sure))

    # --- sekme: düzenle -------------------------------------------------------
    def _sekme_duzenle(self):
        sekme = ttk.Frame(self.sekmeler, style="Kart.TFrame")
        self.sekmeler.add(sekme, text="Düzenle")
        g = self._kart(sekme)
        ttk.Label(g, text="Bağlantı süresini güncelle", style="AltBaslik.TLabel").pack(anchor="w", pady=(0, 6))
        self.g_kaynak = self._durak_secici(g, "Kaynak")
        self.g_hedef = self._durak_secici(g, "Hedef")
        self.g_kaynak.bind("<<ComboboxSelected>>", lambda e: self._vasita_doldur())
        self.g_hedef.bind("<<ComboboxSelected>>", lambda e: self._vasita_doldur())
        ttk.Label(g, text="Hat", style="Soluk.TLabel").pack(anchor="w")
        self.g_vasita = ttk.Combobox(g)
        self.g_vasita.pack(fill="x", pady=(2, 8))
        ttk.Label(g, text="Yeni süre (dk)", style="Soluk.TLabel").pack(anchor="w")
        self.g_sure = ttk.Spinbox(g, from_=1, to=999, width=8)
        self.g_sure.set(20)
        self.g_sure.pack(anchor="w", pady=(2, 10))
        ttk.Button(g, text="Güncelle", style="Ana.TButton", command=self.guncelle).pack(fill="x")

        s = self._kart(sekme)
        ttk.Label(s, text="Durak sil", style="AltBaslik.TLabel").pack(anchor="w", pady=(0, 6))
        self.s_durak = self._durak_secici(s, "Durak")
        ttk.Button(s, text="Durağı ve bağlantılarını sil", command=self.sil).pack(fill="x")

        l = self._kart(sekme)
        ust = ttk.Frame(l, style="Kart.TFrame")
        ust.pack(fill="x")
        ttk.Label(ust, text="İşlem geçmişi", style="AltBaslik.TLabel").pack(side="left")
        ttk.Button(ust, text="Veriyi sıfırla", command=self.veri_yukle).pack(side="right")
        self.log = tk.Listbox(l, height=6, borderwidth=0, highlightthickness=0, bg=KART,
                              fg=SOLUK, font=("Segoe UI", 9))
        self.log.pack(fill="both", expand=True, pady=(6, 0))

    def _vasita_doldur(self):
        k = self.ag.bul(self._id(self.g_kaynak))
        h = self._id(self.g_hedef)
        hatlar = [e.vasita for e in k.komsular if e.hedef == h] if k else []
        self.g_vasita["values"] = hatlar
        if hatlar:
            self.g_vasita.current(0)
            e = next(e for e in k.komsular if e.hedef == h)
            self.g_sure.set(e.sure)

    def _kaydet(self, metin):
        self.log.insert(0, f"{time.strftime('%H:%M:%S')}  {metin}")

    def guncelle(self):
        try:
            sure = int(self.g_sure.get())
        except ValueError:
            messagebox.showwarning("Geçersiz süre", "Süre tam sayı olmalı.")
            return
        k, h, v = self._id(self.g_kaynak), self._id(self.g_hedef), self.g_vasita.get()
        hata = self.ag.baglanti_guncelle(k, h, v, sure)
        if hata:
            messagebox.showwarning("Güncellenemedi", hata)
            return
        self._kaydet(f"{k} → {h} ({hat_bilgi(v)[0]}) = {sure} dk")
        self._durum_yaz()
        if self.son_rota:
            self.rota_bul()

    def sil(self):
        i = self._id(self.s_durak)
        if not self._dogrula(i):
            return
        d = self.ag.bul(i)
        if not messagebox.askyesno("Durak silinsin mi?",
                                   f"{d.id} · {d.ad} ve ona bağlı tüm bağlantılar silinecek.\n"
                                   "Geri almak için 'Veriyi sıfırla'yı kullanabilirsiniz."):
            return
        self.ag.durak_sil(i)
        self._kaydet(f"{i} silindi")
        self._durak_listesi()
        if self.son_rota and any(i in (u, v) for u, v, _, _ in self.son_rota):
            self.son_rota = None
            self.r_sure.config(text="—")
            self.r_ozet.config(text=f"{i} silindiği için rota geçersiz. Yeniden arayın.")
            self.r_tablo.delete(*self.r_tablo.get_children())
        self.ciz()

    # --- sekme: C sonuçları -----------------------------------------------------
    def _sekme_c(self):
        sekme = ttk.Frame(self.sekmeler, style="Kart.TFrame")
        self.sekmeler.add(sekme, text="C Deneyi")
        k = self._kart(sekme)
        ttk.Label(k, text="Performans deneyi (main.c)", style="AltBaslik.TLabel").pack(anchor="w")
        ttk.Label(k, text="performans_sonuclari.csv · m = 3n bağlantı, boyut başına 20 sorgu. Süreler ms.",
                  style="Soluk.TLabel", wraplength=380).pack(anchor="w", pady=(0, 8))
        t = self._tablo(k, ("n", "heap", "idx", "dizi", "bf", "bfs"),
                        ("Durak", "Heap", "Heap+indeks", "Dizi", "B-Ford", "BFS"),
                        (55, 62, 78, 62, 62, 55), 6)
        yol = os.path.join(KLASOR, "performans_sonuclari.csv")
        if os.path.exists(yol):
            with open(yol, encoding="utf-8") as f:
                for r in csv.DictReader(f):
                    t.insert("", "end", values=(
                        r["durak"], r["dijkstra_heap_ms"], r["dijkstra_heap_indeks_ms"],
                        r["dijkstra_dizi_ms"], r["bellman_ford_ms"], r["bfs_ms"]))
        else:
            t.insert("", "end", values=("CSV yok", "", "", "", "", ""))

    # --- veri -------------------------------------------------------------------
    def veri_yukle(self):
        if self.veri_seti.get() == "gercek":
            self.ag.yukle(GERCEK_DURAKLAR, GERCEK_BAGLANTILAR)
            bas, hedef = "D1", "D5"
        else:
            try:
                with open(os.path.join(KLASOR, "duraklar.txt"), encoding="utf-8") as f:
                    dm = f.read()
                with open(os.path.join(KLASOR, "baglantilar.txt"), encoding="utf-8") as f:
                    bm = f.read()
            except OSError as e:
                messagebox.showerror("Dosya okunamadı", str(e))
                self.veri_seti.set("gercek")
                return self.veri_yukle()
            self.ag.yukle(dm, bm)
            bas, hedef = "D1", "D500"
        self._durak_listesi()
        for cb, v in ((self.r_bas, bas), (self.r_hedef, hedef), (self.d_sec, "D3"),
                      (self.g_kaynak, "D2"), (self.g_hedef, "D3"), (self.s_durak, "D3")):
            cb.set(self._ad(v))
        self._vasita_doldur()
        self.son_rota = None
        self._kaydet("Veri yüklendi")
        self.rota_bul()

    def _durak_listesi(self):
        degerler = [f"{d.id} {d.ad}" for d in sorted(self.ag.duraklar(), key=lambda d: (len(d.id), d.id))]
        for cb in self.seciciler:
            cb["values"] = degerler
        self._durum_yaz()

    def _durum_yaz(self):
        self.durum.config(text=f"{self.ag.tablo.boyut} durak · {self.ag.kenar_sayisi()} bağlantı")

    # --- harita -----------------------------------------------------------------
    def ciz(self):
        c = self.harita
        c.delete("all")
        W, H = c.winfo_width(), c.winfo_height()
        if W < 50:
            return
        yol = self.son_rota
        kucuk = self.ag.tablo.boyut <= 30
        if kucuk:
            dugumler = [d.id for d in sorted(self.ag.duraklar(), key=lambda d: (len(d.id), d.id))]
        elif yol:
            dugumler = [yol[0][0]] + [a[1] for a in yol]
        else:
            c.create_text(W / 2, H / 2, text="Rota bulunduğunda burada çizilir.\n"
                          "10.000 duraklık ağda yalnızca rota üzerindeki duraklar gösterilir.",
                          fill=SOLUK, font=("Segoe UI", 11), justify="center")
            return
        if not dugumler:
            return

        # Yılan düzeni: satır başına en fazla 6 durak, her satırda yön değişir, iniş-çıkış (zikzak)
        sutun = min(6, len(dugumler))
        satir_sayisi = (len(dugumler) + sutun - 1) // sutun
        x0, x1 = 90, W - 90
        dy = (H - 160) / max(1, satir_sayisi)
        konum = {}
        ust_dugum = {}
        for i, dg in enumerate(dugumler):
            r, k = divmod(i, sutun)
            if r % 2:
                k = sutun - 1 - k
            x = x0 + (x1 - x0) * (k / max(1, sutun - 1)) if sutun > 1 else W / 2
            yukari = k % 2 == 0
            y = 90 + dy * r + dy / 2 + (-50 if yukari else 50) * (1 if satir_sayisi == 1 else 0.5)
            konum[dg] = (x, y)
            ust_dugum[dg] = yukari

        rota_kenarlari = {(u, v, h) for u, v, _, h in yol} if yol else set()

        # Kenarlar (aynı iki durak arasındaki farklı hatlar kaydırılarak çizilir)
        ciftler = {}
        if kucuk:
            for d in self.ag.tablo:
                for e in d.komsular:
                    if e.hedef in konum:
                        ciftler.setdefault(tuple(sorted((d.id, e.hedef))), []).append((d.id, e))
        else:
            for u, v, dk, h in yol:
                ciftler.setdefault(tuple(sorted((u, v))), []).append((u, Kenar(v, dk, h)))
        rozetler = []
        for (a, b), liste in ciftler.items():
            (ax, ay), (bx, by) = konum[a], konum[b]
            uz = max(1.0, ((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5)
            nx, ny = -(by - ay) / uz, (bx - ax) / uz
            for j, (u, e) in enumerate(liste):
                kay = (j - (len(liste) - 1) / 2) * 14
                aktif = (u, e.hedef, e.vasita) in rota_kenarlari
                ad, renk = hat_bilgi(e.vasita)
                c.create_line(ax + nx * kay, ay + ny * kay, bx + nx * kay, by + ny * kay,
                              fill=renk if aktif or not yol else "#d8d8dd",
                              width=7 if aktif else 4, capstyle="round")
                # Rozet kendi çizgisinin üstünde; aynı çiftteki hatlar çizgi boyunca ayrılır
                oran = 0.5 + (j - (len(liste) - 1) / 2) * 0.34
                mx = ax + (bx - ax) * oran + nx * kay
                my = ay + (by - ay) * oran + ny * kay
                rozetler.append((mx, my, f"{ad} · {e.sure} dk", renk, aktif))

        rotadaki = set(dugumler) if not kucuk else ({yol[0][0]} | {a[1] for a in yol} if yol else set())
        for dg, (x, y) in konum.items():
            d = self.ag.bul(dg)
            uc = yol and dg in (yol[0][0], yol[-1][1])
            r = 11 if uc else 8
            c.create_oval(x - r, y - r, x + r, y + r, fill=VURGU if uc else KART,
                          outline=YAZI if dg in rotadaki or not yol else "#b0b0b5", width=3)
            # Yukarıdaki durakların yazısı üstte, aşağıdakilerin altta: çizgilerle çakışmaz
            yon = -1 if ust_dugum[dg] else 1
            c.create_text(x, y + yon * 22, text=d.ad if d else dg, fill=YAZI,
                          font=("Segoe UI Semibold", 10))
            c.create_text(x, y + yon * 40, text=dg, fill=SOLUK, font=("Segoe UI", 8))

        for mx, my, etiket, renk, aktif in rozetler:
            t = c.create_text(mx, my, text=etiket, fill="white" if aktif else SOLUK,
                              font=("Segoe UI Semibold", 8))
            x1_, y1_, x2_, y2_ = c.bbox(t)
            kutu = c.create_rectangle(x1_ - 6, y1_ - 2, x2_ + 6, y2_ + 2,
                                      fill=renk if aktif else KART, outline=renk if aktif else CIZGI)
            c.tag_raise(t, kutu)

        if yol:
            toplam = sum(a[2] for a in yol)
            c.create_text(24, 26, anchor="w", fill=YAZI, font=("Segoe UI Semibold", 13),
                          text=f"{self._ad(yol[0][0])}  →  {self._ad(yol[-1][1])}   ·   {toplam} dk")
        # Lejant
        x = 24
        for vasita in sorted({e.vasita for u, e in sum(ciftler.values(), [])}):
            ad, renk = hat_bilgi(vasita)
            c.create_line(x, H - 26, x + 22, H - 26, fill=renk, width=5, capstyle="round")
            t = c.create_text(x + 28, H - 26, anchor="w", text=ad, fill=SOLUK, font=("Segoe UI", 9))
            x = c.bbox(t)[2] + 22


if __name__ == "__main__":
    try:  # Windows'ta yüksek DPI ekranlarda bulanıklığı önle
        import ctypes
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        pass
    Uygulama().mainloop()
