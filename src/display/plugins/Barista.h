#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <display/core/Plugin.h>
#include <mutex>
#include <vector>

struct BaristaChoice {
    int bean = 0, basket = 0, rating = 0;
    bool milk = false;
    int seconds = 0;
};

struct BaristaItem {
    int id;
    String name;
};

class BaristaPlugin : public Plugin {
  public:
    void setup(Controller *controller, PluginManager *manager) override;
    void loop() override {}
    BaristaChoice setupChoice();
    bool hasNext();
    uint32_t shotId();
    BaristaChoice shotChoice();
    std::vector<BaristaItem> items(bool beans);
    String name(bool beans, int id);
    bool saveSetup(BaristaChoice choice, bool makeDefault);
    bool review(uint32_t id, BaristaChoice choice, bool makeDefault);
    bool milk(uint32_t id, int seconds);

    // Called by ShotHistory on real extractions only. Storage runs on its worker, never on the LVGL task.
    void beginShot(uint32_t id);
    void openLog(uint32_t id, uint32_t timestamp);
    void finalize(uint32_t id, bool saved);
    void service();

  private:
    struct Edit {
        String key;
        uint32_t shot, ts;
        int bean = -1, basket = -1, rating = -1, steam = -1;
        bool remember = false, ready = true, notes = false;
    };
    bool busy();
    void describe(JsonDocument &doc, bool storage);
    bool accept(JsonVariantConst data, bool restore);
    bool queue(Edit edit);
    String lookup(bool beans, int id);
    void routes(class AsyncWebServer *server);
    std::mutex lock;
    Controller *controller = nullptr;
    uint32_t boot = 0, serial = 0, epoch = 0, current = 0, revision = 0, written = 0;
    bool oneShot = false, finalized = false;
    BaristaChoice defaults, next, shot;
    std::vector<BaristaItem> beans, baskets;
    std::vector<Edit> outbox;
};
extern BaristaPlugin Barista;
