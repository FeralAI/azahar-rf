// Copyright 2019-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE.txt file included.

#include <algorithm>
#include <array>
#include <QColorDialog>
#include <QListView>
#include "citra_qt/configuration/configuration_shared.h"
#include "citra_qt/configuration/configure_enhancements.h"
#include "common/resolution_scale.h"
#include "common/settings.h"
#include "ui_configure_enhancements.h"
#include "video_core/post_processing.h"

namespace {

// The resolution factors to choose from: by the size of the window, and from the console's own
// resolution up to 18 times that in steps of a quarter
constexpr u32 STEPS = Common::ResolutionScale::STEPS;
constexpr int NUM_RESOLUTION_FACTORS = 1 + 17 * STEPS + 1;

float ResolutionFactorAt(int index) {
    return index == 0 ? 0.f : 1.f + static_cast<float>(index - 1) / static_cast<float>(STEPS);
}

int IndexOfResolutionFactor(float factor) {
    return factor == 0.f
               ? 0
               : static_cast<int>(Common::ResolutionScale::Closest(factor).Steps() - STEPS) + 1;
}

// The screen upscalers as the list shows them: by what they cost
constexpr std::array SCREEN_UPSCALERS{
    Settings::ScreenUpscaling::Filter,    Settings::ScreenUpscaling::Light,
    Settings::ScreenUpscaling::Cubic,     Settings::ScreenUpscaling::SGSR1,
    Settings::ScreenUpscaling::SGSR1Edge,
};

Settings::ScreenUpscaling ScreenUpscalingAt(int index) {
    return index >= 0 && index < static_cast<int>(SCREEN_UPSCALERS.size())
               ? SCREEN_UPSCALERS[index]
               : Settings::ScreenUpscaling::Filter;
}

int IndexOfScreenUpscaling(Settings::ScreenUpscaling upscaling) {
    const auto it = std::find(SCREEN_UPSCALERS.begin(), SCREEN_UPSCALERS.end(), upscaling);
    return it != SCREEN_UPSCALERS.end() ? static_cast<int>(it - SCREEN_UPSCALERS.begin()) : 0;
}

} // Anonymous namespace

ConfigureEnhancements::ConfigureEnhancements(QWidget* parent)
    : QWidget(parent), ui(std::make_unique<Ui::ConfigureEnhancements>()) {
    ui->setupUi(this);
    for (int index = 0; index < NUM_RESOLUTION_FACTORS; index++) {
        ui->resolution_factor_combobox->addItem(ResolutionName(index));
        // (The bottom screen's list is the same, with the top screen's resolution in place of the
        // window's size)
        ui->bottom_resolution_factor_combobox->addItem(BottomResolutionName(index));
    }
    for (int index = 0; index < static_cast<int>(SCREEN_UPSCALERS.size()); index++) {
        ui->screen_upscaling_combobox->addItem(ScreenUpscalingName(index));
    }

    SetupPerGameUI();
    SetConfiguration();

    const auto graphics_api = Settings::GetWorkingGraphicsAPI();
    const bool hardware_graphics = graphics_api != Settings::GraphicsAPI::Software;
    ui->resolution_factor_combobox->setEnabled(hardware_graphics);
    // The bottom screen has a resolution of its own only with Vulkan
    ui->bottom_resolution_factor_combobox->setEnabled(graphics_api ==
                                                      Settings::GraphicsAPI::Vulkan);
    // So do the screen upscalers and supersampling
    const bool vulkan = graphics_api == Settings::GraphicsAPI::Vulkan;
    ui->widget_screen_upscaling->setEnabled(vulkan && ui->widget_screen_upscaling->isEnabled());
    ui->widget_upscaling_sharpness->setEnabled(vulkan &&
                                               ui->widget_upscaling_sharpness->isEnabled());
    ui->toggle_upscaling_bottom->setEnabled(vulkan && ui->toggle_upscaling_bottom->isEnabled());
    ui->toggle_supersampling->setEnabled(vulkan && ui->toggle_supersampling->isEnabled());
    ui->antialiasing_combobox->setEnabled(hardware_graphics);

    // TODO(wunk): MSAA requires GPU capabilities to be understood at config-time before the backend
    // has actually been created. Disable all UI MSAA options until this feature is available.
    // Hide all AntiAliasing options that involve MSAA.
    QListView* combobox_view = qobject_cast<QListView*>(ui->antialiasing_combobox->view());
    for (int item_index = 0; item_index < ui->antialiasing_combobox->count(); ++item_index) {
        if (Settings::GetAntiAliasingSampleCount(
                static_cast<Settings::AntiAliasingMethod>(item_index)) > 1) {
            combobox_view->setRowHidden(item_index, true);
            ui->antialiasing_combobox->setItemData(item_index, 0, Qt::UserRole - 1);
        }
    }

    connect(ui->render_3d_combobox, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int currentIndex) {
                updateShaders(static_cast<Settings::StereoRenderOption>(currentIndex));
            });

    ui->toggle_preload_textures->setEnabled(ui->toggle_custom_textures->isChecked());
    ui->toggle_async_custom_loading->setEnabled(ui->toggle_custom_textures->isChecked());
    connect(ui->toggle_custom_textures, &QCheckBox::toggled, this, [this] {
        ui->toggle_preload_textures->setEnabled(ui->toggle_custom_textures->isChecked());
        ui->toggle_async_custom_loading->setEnabled(ui->toggle_custom_textures->isChecked());
        if (!ui->toggle_preload_textures->isEnabled())
            ui->toggle_preload_textures->setChecked(false);
    });
}

ConfigureEnhancements::~ConfigureEnhancements() = default;

void ConfigureEnhancements::SetConfiguration() {

    if (!Settings::IsConfiguringGlobal()) {
        const auto& resolution_factor = Settings::values.resolution_factor;
        ui->resolution_factor_combobox->setCurrentIndex(
            resolution_factor.UsingGlobal()
                ? ConfigurationShared::USE_GLOBAL_INDEX
                : IndexOfResolutionFactor(resolution_factor.GetValue()) +
                      ConfigurationShared::USE_GLOBAL_OFFSET);
        const auto& bottom_resolution_factor = Settings::values.bottom_resolution_factor;
        ui->bottom_resolution_factor_combobox->setCurrentIndex(
            bottom_resolution_factor.UsingGlobal()
                ? ConfigurationShared::USE_GLOBAL_INDEX
                : IndexOfResolutionFactor(bottom_resolution_factor.GetValue()) +
                      ConfigurationShared::USE_GLOBAL_OFFSET);
        ConfigurationShared::SetPerGameSetting(ui->antialiasing_combobox,
                                               &Settings::values.antialiasing);
        ConfigurationShared::SetPerGameSetting(ui->texture_filter_combobox,
                                               &Settings::values.texture_filter);
        ConfigurationShared::SetHighlight(ui->widget_texture_filter,
                                          !Settings::values.texture_filter.UsingGlobal());
        const auto& screen_upscaling = Settings::values.screen_upscaling;
        ui->screen_upscaling_combobox->setCurrentIndex(
            screen_upscaling.UsingGlobal() ? ConfigurationShared::USE_GLOBAL_INDEX
                                           : IndexOfScreenUpscaling(screen_upscaling.GetValue()) +
                                                 ConfigurationShared::USE_GLOBAL_OFFSET);
        ConfigurationShared::SetHighlight(ui->widget_screen_upscaling,
                                          !screen_upscaling.UsingGlobal());
    } else {
        ui->resolution_factor_combobox->setCurrentIndex(
            IndexOfResolutionFactor(Settings::values.resolution_factor.GetValue()));
        ui->bottom_resolution_factor_combobox->setCurrentIndex(
            IndexOfResolutionFactor(Settings::values.bottom_resolution_factor.GetValue()));
        ui->antialiasing_combobox->setCurrentIndex(
            static_cast<int>(Settings::values.antialiasing.GetValue()));
        ui->texture_filter_combobox->setCurrentIndex(
            static_cast<int>(Settings::values.texture_filter.GetValue()));
        ui->screen_upscaling_combobox->setCurrentIndex(
            IndexOfScreenUpscaling(Settings::values.screen_upscaling.GetValue()));
    }

    ui->render_3d_combobox->setCurrentIndex(
        static_cast<int>(Settings::values.render_3d.GetValue()));
    ui->swap_eyes_3d->setChecked(Settings::values.swap_eyes_3d.GetValue());
    ui->factor_3d->setValue(Settings::values.factor_3d.GetValue());
    ui->mono_rendering_eye->setCurrentIndex(
        static_cast<int>(Settings::values.mono_render_option.GetValue()));
    updateShaders(Settings::values.render_3d.GetValue());
    ui->toggle_linear_filter->setChecked(Settings::values.filter_mode.GetValue());
    ui->upscaling_sharpness->setValue(
        static_cast<int>(Settings::values.screen_upscaling_sharpness.GetValue()));
    ui->toggle_upscaling_bottom->setChecked(Settings::values.screen_upscaling_bottom.GetValue());
    ui->toggle_supersampling->setChecked(Settings::values.screen_supersampling.GetValue());
    ui->use_integer_scaling->setChecked(Settings::values.use_integer_scaling.GetValue());
    ui->toggle_dump_textures->setChecked(Settings::values.dump_textures.GetValue());
    ui->toggle_custom_textures->setChecked(Settings::values.custom_textures.GetValue());
    ui->toggle_preload_textures->setChecked(Settings::values.preload_textures.GetValue());
    ui->toggle_async_custom_loading->setChecked(Settings::values.async_custom_loading.GetValue());
    ui->disable_right_eye_render->setChecked(Settings::values.disable_right_eye_render.GetValue());
}

void ConfigureEnhancements::updateShaders(Settings::StereoRenderOption stereo_option) {
    ui->shader_combobox->clear();
    ui->shader_combobox->setEnabled(true);

    if (stereo_option == Settings::StereoRenderOption::Interlaced ||
        stereo_option == Settings::StereoRenderOption::ReverseInterlaced) {
        ui->shader_combobox->addItem(QStringLiteral("Horizontal (builtin)"));
        ui->shader_combobox->setCurrentIndex(0);
        ui->shader_combobox->setEnabled(false);
        return;
    }

    std::string current_shader;
    if (stereo_option == Settings::StereoRenderOption::Anaglyph) {
        ui->shader_combobox->addItem(QStringLiteral("Dubois (builtin)"));
        current_shader = Settings::values.anaglyph_shader_name.GetValue();
    } else {
        ui->shader_combobox->addItem(QStringLiteral("None (builtin)"));
        current_shader = Settings::values.pp_shader_name.GetValue();
    }

    ui->shader_combobox->setCurrentIndex(0);

    for (const auto& shader : VideoCore::GetPostProcessingShaderList(
             stereo_option == Settings::StereoRenderOption::Anaglyph)) {
        ui->shader_combobox->addItem(QString::fromStdString(shader));
        if (current_shader == shader)
            ui->shader_combobox->setCurrentIndex(ui->shader_combobox->count() - 1);
    }
}

QString ConfigureEnhancements::ResolutionName(int index) const {
    const float factor = ResolutionFactorAt(index);
    if (factor == 0.f) {
        return tr("Auto (Window Size)");
    }
    if (factor == 1.f) {
        return tr("Native (400x240)");
    }
    return tr("%1x Native (%2x%3)").arg(factor).arg(400.f * factor).arg(240.f * factor);
}

QString ConfigureEnhancements::ScreenUpscalingName(int index) const {
    switch (ScreenUpscalingAt(index)) {
    case Settings::ScreenUpscaling::Light:
        return tr("Light");
    case Settings::ScreenUpscaling::Cubic:
        return tr("Cubic");
    case Settings::ScreenUpscaling::SGSR1:
        return QStringLiteral("SGSR 1");
    case Settings::ScreenUpscaling::SGSR1Edge:
        return QStringLiteral("SGSR 1 Edge");
    case Settings::ScreenUpscaling::Filter:
        break;
    }
    return tr("None");
}

QString ConfigureEnhancements::BottomResolutionName(int index) const {
    const float factor = ResolutionFactorAt(index);
    if (factor == 0.f) {
        return tr("Same as Top Screen");
    }
    if (factor == 1.f) {
        return tr("Native (320x240)");
    }
    return tr("%1x Native (%2x%3)").arg(factor).arg(320.f * factor).arg(240.f * factor);
}

void ConfigureEnhancements::RetranslateUI() {
    ui->retranslateUi(this);
    auto* const combobox = ui->resolution_factor_combobox;
    const int first = combobox->count() - NUM_RESOLUTION_FACTORS;
    for (int index = 0; index < NUM_RESOLUTION_FACTORS; index++) {
        combobox->setItemText(first + index, ResolutionName(index));
    }
    auto* const bottom_combobox = ui->bottom_resolution_factor_combobox;
    const int bottom_first = bottom_combobox->count() - NUM_RESOLUTION_FACTORS;
    for (int index = 0; index < NUM_RESOLUTION_FACTORS; index++) {
        bottom_combobox->setItemText(bottom_first + index, BottomResolutionName(index));
    }
    auto* const upscaling_combobox = ui->screen_upscaling_combobox;
    const int upscaling = static_cast<int>(SCREEN_UPSCALERS.size());
    const int upscaling_first = upscaling_combobox->count() - upscaling;
    for (int index = 0; index < upscaling; index++) {
        upscaling_combobox->setItemText(upscaling_first + index, ScreenUpscalingName(index));
    }
}

void ConfigureEnhancements::ApplyConfiguration() {
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.resolution_factor,
                                             ui->resolution_factor_combobox, ResolutionFactorAt);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.bottom_resolution_factor,
                                             ui->bottom_resolution_factor_combobox,
                                             ResolutionFactorAt);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.antialiasing,
                                             ui->antialiasing_combobox);
    Settings::values.render_3d =
        static_cast<Settings::StereoRenderOption>(ui->render_3d_combobox->currentIndex());
    Settings::values.swap_eyes_3d = ui->swap_eyes_3d->isChecked();
    Settings::values.factor_3d = ui->factor_3d->value();
    Settings::values.mono_render_option =
        static_cast<Settings::MonoRenderOption>(ui->mono_rendering_eye->currentIndex());
    if (Settings::values.render_3d.GetValue() == Settings::StereoRenderOption::Anaglyph) {
        Settings::values.anaglyph_shader_name =
            ui->shader_combobox->itemText(ui->shader_combobox->currentIndex()).toStdString();
    } else if (Settings::values.render_3d.GetValue() == Settings::StereoRenderOption::Off) {
        Settings::values.pp_shader_name =
            ui->shader_combobox->itemText(ui->shader_combobox->currentIndex()).toStdString();
    }
    Settings::values.disable_right_eye_render = ui->disable_right_eye_render->isChecked();

    ConfigurationShared::ApplyPerGameSetting(&Settings::values.filter_mode,
                                             ui->toggle_linear_filter, linear_filter);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.screen_upscaling,
                                             ui->screen_upscaling_combobox, ScreenUpscalingAt);
    if (Settings::IsConfiguringGlobal() &&
        Settings::values.screen_upscaling_sharpness.UsingGlobal()) {
        // (Set for all games only: a spin box has no "use global" state)
        Settings::values.screen_upscaling_sharpness.SetValue(
            static_cast<u32>(ui->upscaling_sharpness->value()));
    }
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.screen_upscaling_bottom,
                                             ui->toggle_upscaling_bottom, upscaling_bottom);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.screen_supersampling,
                                             ui->toggle_supersampling, supersampling);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.use_integer_scaling,
                                             ui->use_integer_scaling, use_integer_scaling);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.texture_filter,
                                             ui->texture_filter_combobox);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.dump_textures,
                                             ui->toggle_dump_textures, dump_textures);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.custom_textures,
                                             ui->toggle_custom_textures, custom_textures);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.preload_textures,
                                             ui->toggle_preload_textures, preload_textures);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.async_custom_loading,
                                             ui->toggle_async_custom_loading, async_custom_loading);
    ConfigurationShared::ApplyPerGameSetting(&Settings::values.disable_right_eye_render,
                                             ui->disable_right_eye_render,
                                             disable_right_eye_render);
}

void ConfigureEnhancements::SetupPerGameUI() {
    // Block the global settings if a game is currently running that overrides them
    if (Settings::IsConfiguringGlobal()) {
        ui->widget_resolution->setEnabled(Settings::values.resolution_factor.UsingGlobal());
        ui->widget_bottom_resolution->setEnabled(
            Settings::values.bottom_resolution_factor.UsingGlobal());
        ui->widget_antialiasing->setEnabled(Settings::values.antialiasing.UsingGlobal());
        ui->widget_texture_filter->setEnabled(Settings::values.texture_filter.UsingGlobal());
        ui->toggle_linear_filter->setEnabled(Settings::values.filter_mode.UsingGlobal());
        ui->widget_screen_upscaling->setEnabled(Settings::values.screen_upscaling.UsingGlobal());
        ui->widget_upscaling_sharpness->setEnabled(
            Settings::values.screen_upscaling_sharpness.UsingGlobal());
        ui->toggle_upscaling_bottom->setEnabled(
            Settings::values.screen_upscaling_bottom.UsingGlobal());
        ui->toggle_supersampling->setEnabled(Settings::values.screen_supersampling.UsingGlobal());
        ui->use_integer_scaling->setEnabled(Settings::values.use_integer_scaling.UsingGlobal());
        ui->toggle_dump_textures->setEnabled(Settings::values.dump_textures.UsingGlobal());
        ui->toggle_custom_textures->setEnabled(Settings::values.custom_textures.UsingGlobal());
        ui->toggle_preload_textures->setEnabled(Settings::values.preload_textures.UsingGlobal());
        ui->toggle_async_custom_loading->setEnabled(
            Settings::values.async_custom_loading.UsingGlobal());
        ui->disable_right_eye_render->setEnabled(
            Settings::values.disable_right_eye_render.UsingGlobal());
        return;
    }

    ui->render_3d_combobox->setEnabled(false);
    ui->factor_3d->setEnabled(false);
    ui->mono_rendering_eye->setEnabled(false);

    ui->widget_shader->setVisible(false);
    ui->widget_upscaling_sharpness->setEnabled(false);

    ConfigurationShared::SetColoredTristate(ui->toggle_linear_filter, Settings::values.filter_mode,
                                            linear_filter);
    ConfigurationShared::SetColoredTristate(
        ui->toggle_upscaling_bottom, Settings::values.screen_upscaling_bottom, upscaling_bottom);
    ConfigurationShared::SetColoredTristate(ui->toggle_supersampling,
                                            Settings::values.screen_supersampling, supersampling);
    ConfigurationShared::SetColoredTristate(
        ui->use_integer_scaling, Settings::values.use_integer_scaling, use_integer_scaling);
    ConfigurationShared::SetColoredTristate(ui->toggle_dump_textures,
                                            Settings::values.dump_textures, dump_textures);
    ConfigurationShared::SetColoredTristate(ui->toggle_custom_textures,
                                            Settings::values.custom_textures, custom_textures);
    ConfigurationShared::SetColoredTristate(ui->toggle_preload_textures,
                                            Settings::values.preload_textures, preload_textures);
    ConfigurationShared::SetColoredTristate(ui->toggle_async_custom_loading,
                                            Settings::values.async_custom_loading,
                                            async_custom_loading);
    ConfigurationShared::SetColoredTristate(ui->disable_right_eye_render,
                                            Settings::values.disable_right_eye_render,
                                            disable_right_eye_render);

    ConfigurationShared::SetColoredComboBox(
        ui->resolution_factor_combobox, ui->widget_resolution,
        IndexOfResolutionFactor(Settings::values.resolution_factor.GetValue(true)));

    ConfigurationShared::SetColoredComboBox(
        ui->bottom_resolution_factor_combobox, ui->widget_bottom_resolution,
        IndexOfResolutionFactor(Settings::values.bottom_resolution_factor.GetValue(true)));

    ConfigurationShared::SetColoredComboBox(
        ui->screen_upscaling_combobox, ui->widget_screen_upscaling,
        IndexOfScreenUpscaling(Settings::values.screen_upscaling.GetValue(true)));

    ConfigurationShared::SetColoredComboBox(
        ui->antialiasing_combobox, ui->widget_antialiasing,
        static_cast<int>(Settings::values.antialiasing.GetValue(true)));

    ConfigurationShared::SetColoredComboBox(
        ui->texture_filter_combobox, ui->widget_texture_filter,
        static_cast<int>(Settings::values.texture_filter.GetValue(true)));
}
