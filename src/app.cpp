#include "app.hpp"

#include "app_identity.h"
#include "pages/cellular/cellular_view.hpp"

#include <memory>

namespace {

struct AppState {
    std::unique_ptr<CellularViewModel> view_model;
    std::unique_ptr<CellularView> view;
    lv_timer_t *poll_timer = nullptr;
};

AppState app_state;

void app_close();

void poll_modem(lv_timer_t *timer)
{
    auto *view_model = static_cast<CellularViewModel *>(lv_timer_get_user_data(timer));
    if (view_model) view_model->poll();
}

void app_open(const cm0_app_context_t *context)
{
    app_close();
    if (!context || !context->root) return;

    app_state.view_model = std::make_unique<CellularViewModel>();
    app_state.view       = std::make_unique<CellularView>(*app_state.view_model);
    app_state.view->create(context->root, LILYGO_UI_CELLULAR_APP_NAME);
    app_state.poll_timer = lv_timer_create(poll_modem, 75, app_state.view_model.get());
    app_state.view_model->refresh();
}

void app_close()
{
    if (app_state.poll_timer) {
        lv_timer_delete(app_state.poll_timer);
        app_state.poll_timer = nullptr;
    }
    if (app_state.view) app_state.view->destroy();
    app_state.view.reset();
    app_state.view_model.reset();
}

const cm0_app_descriptor_t app_descriptor{
    CM0_APP_API_VERSION, sizeof(cm0_app_descriptor_t), LILYGO_UI_CELLULAR_APP_ID, app_open, app_close,
};

}  // namespace

extern "C" const cm0_app_descriptor_t *cm0_app_get_descriptor()
{
    return &app_descriptor;
}
