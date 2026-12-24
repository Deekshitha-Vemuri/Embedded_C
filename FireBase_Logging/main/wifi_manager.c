
#include <stdbool.h>

#include< wifi_manager.h>
#include "config.h"

#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"

static const char *TAG = "WIFI_MANAGER";

/* Wi-Fi state shared between application tasks and event callbacks. */
static volatile bool wifi_enabled = false;
static volatile bool wifi_connected = false;
static bool wifi_initialized = false;

/* Default station network interface. */
static esp_netif_t *wifi_netif = NULL;

/* Event handler registration handles. */
static esp_event_handler_instance_t wifi_event_instance;
static esp_event_handler_instance_t ip_event_instance;


/* ---------------------------------------------------------
   1. Initialize NVS storage
   --------------------------------------------------------- */
static esp_err_t wifi_nvs_init(void)
{
    esp_err_t result = nvs_flash_init();

    if (result == ESP_ERR_NVS_NO_FREE_PAGES ||
        result == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_LOGW(TAG, "NVS recovery required");

        result = nvs_flash_erase();

        if (result != ESP_OK)
        {
            return result;
        }

        result = nvs_flash_init();
    }

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "NVS initialization failed: %s",
                 esp_err_to_name(result));
        return result;
    }

    ESP_LOGI(TAG, "NVS initialized successfully");

    return ESP_OK;
}


/* ---------------------------------------------------------
   2. Handle Wi-Fi and IP events
   --------------------------------------------------------- */
static void wifi_event_handler(
    void *argument,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    (void)argument;

    if (event_base == WIFI_EVENT)
    {
        switch (event_id)
        {
            case WIFI_EVENT_STA_START:

                ESP_LOGI(TAG, "Wi-Fi station started");

                if (wifi_enabled)
                {
                    esp_err_t result = esp_wifi_connect();

                    if (result != ESP_OK)
                    {
                        ESP_LOGE(TAG, "Initial connection request failed: %s",
                                 esp_err_to_name(result));
                    }
                }

                break;


            case WIFI_EVENT_STA_CONNECTED:

                ESP_LOGI(TAG, "Connected to Wi-Fi access point");

                break;


            case WIFI_EVENT_STA_DISCONNECTED:
            {
                wifi_connected = false;

                wifi_event_sta_disconnected_t *event =
                    (wifi_event_sta_disconnected_t *)event_data;

                ESP_LOGW(TAG, "Wi-Fi disconnected. Reason: %d",
                         event->reason);

                if (wifi_enabled)
                {
                    ESP_LOGI(TAG, "Attempting Wi-Fi reconnection");

                    esp_err_t result = esp_wifi_connect();

                    if (result != ESP_OK)
                    {
                        ESP_LOGE(TAG, "Reconnection request failed: %s",
                                 esp_err_to_name(result));
                    }
                }

                break;
            }

            default:
                break;
        }
    }

    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *event =
            (ip_event_got_ip_t *)event_data;

        wifi_connected = true;

        ESP_LOGI(TAG, "IP address acquired: " IPSTR,
                 IP2STR(&event->ip_info.ip));
    }
}


/* ---------------------------------------------------------
   3. Initialize Wi-Fi in station mode
   --------------------------------------------------------- */
esp_err_t wifi_manager_init(void)
{
    if (wifi_initialized)
    {
        return ESP_OK;
    }

    esp_err_t result;

    /* Initialize persistent storage required by Wi-Fi. */
    result = wifi_nvs_init();

    if (result != ESP_OK)
    {
        return result;
    }

    /* Initialize TCP/IP network stack. */
    result = esp_netif_init();

    if (result != ESP_OK &&
        result != ESP_ERR_INVALID_STATE)
    {
        ESP_LOGE(TAG, "Network interface initialization failed");
        return result;
    }

    /* Create the default system event loop. */
    result = esp_event_loop_create_default();

    if (result != ESP_OK &&
        result != ESP_ERR_INVALID_STATE)
    {
        ESP_LOGE(TAG, "Event loop creation failed");
        return result;
    }

    /* Create the Wi-Fi station network interface. */
    wifi_netif = esp_netif_create_default_wifi_sta();

    if (wifi_netif == NULL)
    {
        ESP_LOGE(TAG, "Failed to create Wi-Fi station interface");
        return ESP_FAIL;
    }

    /* Initialize the Wi-Fi driver with default settings. */
    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();

    result = esp_wifi_init(&wifi_init_config);

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Wi-Fi driver initialization failed");
        return result;
    }

    /* Configure station mode. */
    result = esp_wifi_set_mode(WIFI_MODE_STA);

    if (result != ESP_OK)
    {
        return result;
    }

    /* Configure Wi-Fi credentials. */
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASSWORD
        }
    };

    result = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Wi-Fi configuration failed");
        return result;
    }

    /* Register Wi-Fi event callback. */
    result = esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        &wifi_event_handler,
        NULL,
        &wifi_event_instance);

    if (result != ESP_OK)
    {
        return result;
    }

    /* Register IP acquisition callback. */
    result = esp_event_handler_instance_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        &wifi_event_handler,
        NULL,
        &ip_event_instance);

    if (result != ESP_OK)
    {
        return result;
    }

    wifi_enabled = true;

    /* Start Wi-Fi driver. */
    result = esp_wifi_start();

    if (result != ESP_OK)
    {
        wifi_enabled = false;
        return result;
    }

    
    wifi_initialized = true;

    ESP_LOGI(TAG, "Wi-Fi manager initialized");

    return ESP_OK;
}


/* ---------------------------------------------------------
   4. Enable or disable Wi-Fi
   --------------------------------------------------------- */
esp_err_t wifi_manager_set_enabled(bool enabled)
{
    if (!wifi_initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (enabled == wifi_enabled)
    {
        return ESP_OK;
    }

    if (enabled)
    {
        wifi_enabled = true;

        esp_err_t result = esp_wifi_start();

        if (result != ESP_OK)
        {
            wifi_enabled = false;
            return result;
        }


        ESP_LOGI(TAG, "Wi-Fi enabled");

        return ESP_OK;
    }

    /* Disable reconnection before stopping the driver. */
    wifi_enabled = false;
    wifi_connected = false;

    esp_err_t result = esp_wifi_stop();

    if (result != ESP_OK)
    {
        return result;
    }


    ESP_LOGW(TAG, "Wi-Fi disabled");

    return ESP_OK;
}


/* ---------------------------------------------------------
   5. Return current connection status
   --------------------------------------------------------- */
bool wifi_manager_is_connected(void)
{
    return wifi_connected;
}
