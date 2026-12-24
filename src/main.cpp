#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/string.hpp>
#include <string>
#include <vector>

using namespace ftxui;
namespace fs = std::filesystem;
Component Scroller(Component child, int* selected) {
  class ScrollerBase : public ComponentBase {
   public:
    ScrollerBase(Component child, int* selected) : selected_(selected) {
      Add(child);
    }

   private:
    Element OnRender() final {
      auto focused = Focused() ? focus : ftxui::select;
      auto style = Focused() ? inverted : nothing;

      Element background = ComponentBase::Render();
      background->ComputeRequirement();
      size_ = background->requirement().min_y;

      *selected_ = std::max(0, std::min(size_ - 1, *selected_));

      return dbox({
                 std::move(background),
                 vbox({
                     text("") | size(HEIGHT, EQUAL, *selected_),
                     text("") | style | focused,
                 }),
             }) |
             vscroll_indicator | yframe | yflex | reflect(box_);
    }

    bool OnEvent(Event event) final {
      if (event.is_mouse() && box_.Contain(event.mouse().x, event.mouse().y)) {
        TakeFocus();
      }

      int selected_old = *selected_;
      if (event == Event::ArrowUp || event == Event::Character('k') ||
          (event.is_mouse() && event.mouse().button == Mouse::WheelUp)) {
        (*selected_)--;
      }
      if (event == Event::ArrowDown || event == Event::Character('j') ||
          (event.is_mouse() && event.mouse().button == Mouse::WheelDown)) {
        (*selected_)++;
      }
      if (event == Event::PageDown) {
        *selected_ += box_.y_max - box_.y_min;
      }
      if (event == Event::PageUp) {
        *selected_ -= box_.y_max - box_.y_min;
      }
      if (event == Event::Home) {
        *selected_ = 0;
      }
      if (event == Event::End) {
        *selected_ = size_;
      }

      *selected_ = std::max(0, std::min(size_ - 1, *selected_));
      return selected_old != *selected_;
    }

    bool Focusable() const final { return true; }

    int* selected_;
    int size_ = 0;
    Box box_;
  };

  return Make<ScrollerBase>(std::move(child), selected);
}

std::string naMaleLitery(std::string tekst) {
  std::transform(tekst.begin(), tekst.end(), tekst.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return tekst;
}


std::vector<std::string> zawijaj(const std::string& s, int szer) {
  std::vector<std::string> wynik;
  if (s.empty()) {
    wynik.push_back(" ");
    return wynik;
  }

  std::string biezacy;
  auto flush = [&] {
    if (!biezacy.empty()) {
      wynik.push_back(biezacy);
      biezacy.clear();
    }
  };

  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && s[i] == ' ') i++;
    size_t start = i;
    while (i < s.size() && s[i] != ' ') i++;
    if (start == i) break;
    std::string slowo = s.substr(start, i - start);

    if (string_width(slowo) > szer) {
      // Slowo dluzsze niz wiersz - lamiemy je po znakach.
      flush();
      for (const auto& g : Utf8ToGlyphs(slowo)) {
        if (string_width(biezacy) + string_width(g) > szer) flush();
        biezacy += g;
      }
    } else if (biezacy.empty()) {
      biezacy = slowo;
    } else if (string_width(biezacy) + 1 + string_width(slowo) <= szer) {
      biezacy += " " + slowo;
    } else {
      flush();
      biezacy = slowo;
    }
  }
  flush();
  if (wynik.empty()) wynik.push_back(" ");
  return wynik;
}

std::vector<std::string> szukaj(const std::string& dzial, const fs::path& folder_aplikacji) {
  std::string klucz = naMaleLitery(dzial);
  std::string nazwa_pliku;

  if (klucz == "wpf") {
    nazwa_pliku = "wpf.txt";
  } else if (klucz == "angular") {
    nazwa_pliku = "angular.txt";
  } else if (klucz == "c#") {
    nazwa_pliku = "csharp.txt";
  } else if (klucz == "android") {
    nazwa_pliku = "android.txt";
  } else if (klucz == "c++") {
    nazwa_pliku = "cpp.txt";
  }
  else {
    return {"Nieznany dzial! Wpisz: wpf, angular, c# lub android."};
  }

  fs::path pelna_sciezka = folder_aplikacji / "doc" / nazwa_pliku;

  std::ifstream plik(pelna_sciezka);
  if (!plik.is_open()) {
    return {"Blad: Nie udalo sie otworzyc pliku: " + pelna_sciezka.string()};
  }

  std::vector<std::string> linie;
  std::string linia;
  while (std::getline(plik, linia)) {
    if (!linia.empty() && linia.back() == '\r') {
      linia.pop_back();
    }
    linie.push_back(linia);
  }
  plik.close();

  if (linie.empty()) {
    return {"Plik " + nazwa_pliku + " jest pusty."};
  }

  return linie;
}

struct Wiersz {
  std::string tekst;
  int linia;  // indeks linii w pliku, z ktorej pochodzi ten wiersz
};

int main(int argc, char* argv[]) {
  fs::path folder_aplikacji = fs::weakly_canonical(fs::path(argv[0])).parent_path();

  auto screen = ScreenInteractive::Fullscreen();

  std::string doc;
  std::vector<std::string> linie_pliku = {
      "Wpisz nazwe dzialu (wpf, angular, c#, android,c++) i nacisnij Enter...",
      "",
      "Ctrl+F - wyszukiwarka slow kluczowych w otwartym dokumencie."};

  // --- Zawijanie wierszy (cache) ---
  std::vector<Wiersz> wiersze;
  std::vector<int> pierwszy_wiersz;  // linia pliku -> pierwszy wiersz na ekranie
  int szer_zawijania = 0;
  bool dokument_zmieniony = true;

  auto zawin = [&] {
    int szer = std::max(10, screen.dimx() - 4);
    if (!dokument_zmieniony && szer == szer_zawijania) return;
    szer_zawijania = szer;
    dokument_zmieniony = false;
    wiersze.clear();
    pierwszy_wiersz.clear();
    for (int i = 0; i < (int)linie_pliku.size(); ++i) {
      pierwszy_wiersz.push_back((int)wiersze.size());
      for (auto& w : zawijaj(linie_pliku[i], szer)) {
        wiersze.push_back({std::move(w), i});
      }
    }
  };


  int pozycja = 0;
  int tryb = 0;  
  std::string fraza;
  std::vector<int> wyniki;  
  int idx_wyniku = 0;
  int aktualna_linia = -1; 

  auto tresc_dokumentu = Renderer([&] {
    zawin();
    Elements elementy;
    for (const auto& w : wiersze) {
      Element e = text(w.tekst);
      if (w.linia == aktualna_linia) {
        e = e | bgcolor(Color::Yellow) | color(Color::Black);
      }
      elementy.push_back(std::move(e));
    }
    return vbox(std::move(elementy));
  });

  auto obszar_przewijany = Scroller(tresc_dokumentu, &pozycja);

  auto skocz_do_wyniku = [&] {
    if (wyniki.empty()) {
      aktualna_linia = -1;
      return;
    }
    zawin();
    aktualna_linia = wyniki[idx_wyniku];
    pozycja = pierwszy_wiersz[aktualna_linia];
  };

  auto przelicz_wyniki = [&] {
    wyniki.clear();
    idx_wyniku = 0;
    aktualna_linia = -1;
    if (fraza.empty()) return;
    std::string klucz = naMaleLitery(fraza);
    for (int i = 0; i < (int)linie_pliku.size(); ++i) {
      if (naMaleLitery(linie_pliku[i]).find(klucz) != std::string::npos) {
        wyniki.push_back(i);
      }
    }
    skocz_do_wyniku();
  };

  auto nastepny = [&] {
    
    if (wyniki.empty()) return;
    idx_wyniku = (idx_wyniku + 1) % (int)wyniki.size();
    skocz_do_wyniku();
  };
  auto poprzedni = [&] {
    if (wyniki.empty()) return;
    idx_wyniku = (idx_wyniku + (int)wyniki.size() - 1) % (int)wyniki.size();
    skocz_do_wyniku();
  };
  auto zamknij_wyszukiwarke = [&] {
    tryb = 0;
    obszar_przewijany->TakeFocus();
  };

  auto wykonaj_szukanie = [&] {
    linie_pliku = szukaj(doc, folder_aplikacji);
    dokument_zmieniony = true;
    pozycja = 0;
    wyniki.clear();
    aktualna_linia = -1;
    obszar_przewijany->TakeFocus();
  };
auto wykonaj_szukanie_enter = [&] {
    doc.pop_back();
    linie_pliku = szukaj(doc, folder_aplikacji);
    dokument_zmieniony = true;
    pozycja = 0;

    wyniki.clear();
    aktualna_linia = -1;
    obszar_przewijany->TakeFocus();
  };
  InputOption opcje_input;
  opcje_input.on_enter = wykonaj_szukanie_enter;

  Component input = Input(&doc, "Wpisz nazwę działu...", opcje_input);
  Component button = Button("szukaj", wykonaj_szukanie);
  Component quit_btn = Button("Wyjdz", screen.ExitLoopClosure());

  auto layout = Container::Vertical({
      input,
      Container::Horizontal({button, quit_btn}),
      obszar_przewijany,
  });


  InputOption opcje_fraza;
  opcje_fraza.on_change = przelicz_wyniki;
  opcje_fraza.on_enter = nastepny;
  Component input_fraza = Input(&fraza, "slowo kluczowe...", opcje_fraza);
  Component btn_poprz = Button("< Poprzedni", poprzedni);
  Component btn_nast = Button("Nastepny >", nastepny);
  Component btn_zamknij = Button("Zamknij", zamknij_wyszukiwarke);

  auto okno_layout = Container::Vertical({
      input_fraza,
      Container::Horizontal({btn_poprz, btn_nast, btn_zamknij}),
  });

  auto zawartosc_okna = Renderer(okno_layout, [&] {
    std::string info;
    if (fraza.empty()) {
      info = "Wpisz slowo kluczowe";
    } else if (wyniki.empty()) {
      info = "Brak wynikow";
    } else {
      info = "Wynik " + std::to_string(idx_wyniku + 1) + " / " +
             std::to_string(wyniki.size());
    }
    return vbox({
        hbox(text("fraza: "), input_fraza->Render() | flex),
        separator(),
        text(info) | dim,
        separator(),
        hbox({btn_poprz->Render(), btn_nast->Render(), btn_zamknij->Render()}),
        text("Enter - nastepny, Esc - zamknij") | dim,
    });
  });

 
  int okno_lewo = 10;
  int okno_gora = 5;
  int okno_szer = 50;
  int okno_wys = 10;
  bool okno_ustawione = false;  

  auto okno_szukania = Window({
      .inner = zawartosc_okna,
      .left = &okno_lewo,
      .top = &okno_gora,
      .width = &okno_szer,
      .height = &okno_wys,
  });

  auto okno_z_esc = CatchEvent(okno_szukania, [&](Event e) {
    if (e == Event::Escape) {
      zamknij_wyszukiwarke();
      return true;
    }
    return false;
  });


  auto glowny = Container::Tab({layout, okno_z_esc}, &tryb);

  auto renderer = Renderer(glowny, [&] {
    Element strona = vbox({
                         text("docker") | bold | color(Color::Cyan),
                         separator(),
                         hbox(text("dzial: "), input->Render()),
                         separator(),
                         hbox({button->Render(), quit_btn->Render()}),
                         separator(),
                         obszar_przewijany->Render() | flex,
                     }) |
                     border;
    if (tryb == 1) {
      return dbox({std::move(strona), okno_z_esc->Render()});
    }
    return strona;
  });

  auto z_skrotem = CatchEvent(renderer, [&](Event e) {
    if (e == Event::CtrlF) {
      if (!okno_ustawione) { 
        okno_lewo = std::max(0, (screen.dimx() - okno_szer) / 2);
        okno_gora = std::max(0, (screen.dimy() - okno_wys) / 3);
        okno_ustawione = true;
      }
      tryb = 1;
      input_fraza->TakeFocus();
      return true;
    }
    return false;
  });

  screen.Loop(z_skrotem);
  return 0;
}