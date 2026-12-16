// Compile with the same ImGui sources and libraries as the editor, as a console test.
#include "editor.cpp"
#include <cassert>
#include <iostream>

int main(int argc, char** argv)
{
    assert(argc == 2);
    const auto root = std::filesystem::absolute(argv[1]);
    std::filesystem::create_directories(root);
    const auto file = root / "scenes.json";
    // A unique test directory prevents overwriting user scene data.
    assert(!std::filesystem::exists(file));
    _wputenv_s(L"FENN_DATA_DIR", root.c_str());
    check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    {
        Preview preview;
        preview.load_scenes();
        check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &preview.device, nullptr, &preview.context));
        EditorSource image;
        image.id = "existing-image";
        image.image_path = root / "missing.png";
        image.image_visible = false;
        image.transform = ImageTransform{10, 20, 800, 400, 0.5f, 30};
        preview.scenes[0].sources.push_back(std::move(image));
        preview.add_text();
        auto& text = preview.scenes[0].sources[1];
        const auto id = text.id;
        assert(text.is_text && text.image && text.transform);
        const int old_width = text.transform->width;
        text.text.content = "Fenn\nCamera";
        text.text.font_size = 128;
        text.text.color = {0.25f, 0.5f, 1, 0.75f};
        text.transform->rotation = -45;
        text.transform->opacity = 0.6f;
        text.text_dirty = true;
        preview.request_transform_save();
        preview.save_pending_changes(); // Close before the rendering debounce expires.
        assert(!text.text_dirty && text.image && text.transform->width != old_width);
        const auto final = *text.transform;
        Preview restored;
        restored.load_scenes();
        assert(!restored.load_failed && restored.scenes[0].sources.size() == 2);
        assert(restored.scenes[0].selected_source == 1);
        const auto& preserved = restored.scenes[0].sources[0];
        assert(!preserved.is_text && preserved.id == "existing-image" && !preserved.image_visible);
        assert(preserved.transform->rotation == 30 && preserved.transform->width == 800);
        auto& loaded = restored.scenes[0].sources[1];
        assert(loaded.is_text && loaded.id == id && loaded.text.content == "Fenn\nCamera");
        assert(loaded.text.font_size == 128 && loaded.text.color == text.text.color);
        assert(loaded.transform->rotation == -45 && loaded.transform->opacity == 0.6f);
        restored.device = preview.device;
        restored.context = preview.context;
        restored.ensure_source_loaded(loaded);
        assert(loaded.image && loaded.transform->width == final.width && loaded.transform->height == final.height);
        auto stored = nlohmann::json::parse(std::ifstream(file));
        assert(stored["version"] == 5 && !stored["scenes"][0]["sources"][1].contains("image_path"));
        // Every earlier source schema still loads as images with preserved transforms.
        for (int version = 1; version <= 4; ++version) {
            auto legacy = stored;
            legacy["version"] = version;
            legacy["scenes"][0]["sources"].erase(1);
            legacy["scenes"][0]["selected_source"] = 0;
            legacy["scenes"][0]["sources"][0].erase("type");
            if (version == 1) {
                legacy["scenes"][0]["image_path"] = stored["scenes"][0]["sources"][0]["image_path"];
                legacy["scenes"][0]["visible"] = false;
            }
            { std::ofstream output(file); output << legacy.dump(2); }
            Preview migrated;
            migrated.load_scenes();
            assert(!migrated.load_failed && migrated.scenes[0].sources.size() == 1);
            assert(!migrated.scenes[0].sources[0].is_text && !migrated.scenes[0].sources[0].image_visible);
        }
        stored["scenes"][0]["sources"][1]["text"]["font_size"] = 0;
        const auto invalid = stored.dump(2);
        { std::ofstream output(file); output << invalid; }
        Preview rejected;
        rejected.load_scenes();
        assert(rejected.load_failed);
        rejected.save_requested = true;
        rejected.save_pending_changes();
        std::ifstream input(file);
        assert(std::string(std::istreambuf_iterator<char>(input), {}) == invalid);
    }
    CoUninitialize();
    std::cout << "Passed mixed sources, text rendering, close-time edits, transforms, migration, and invalid-data preservation.\n";
}
