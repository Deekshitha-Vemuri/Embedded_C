
/*
    Task 51 - MQTT Sensor Publisher

    Description:
    1. Connect to the local Mosquitto broker.
    2. Generate simulated readings from two sensors.
    3. Convert readings into JSON payloads.
    4. Publish messages using MQTT QoS 1.
    5. Track successful message delivery.
    6. Reconnect automatically after connection loss.
    7. Disconnect and release resources safely.

    Build command (run from the task51 directory):

    cl /nologo /std:c17 /W4 /TC ^
    /I"D:\SOFT\paho.mqtt.c-master\paho.mqtt.c-master\src" ^
    mqtt_publisher.c sensor.c ^
    /Fe:task51.exe ^
    /link ^
    /LIBPATH:"D:\SOFT\paho.mqtt.c-master\paho.mqtt.c-master\build\src\Release" ^
    paho-mqtt3a.lib

*/

#define WIN32_LEAN_AND_MEAN

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#include "MQTTAsync.h"

#include "config.h"
#include "sensor.h"

/* Application state shared with MQTT callbacks */
typedef struct
{
    CRITICAL_SECTION lock;

    int connected;

    HANDLE connect_event;
    HANDLE disconnect_event;

} ApplicationState;

/* Global flag set when Ctrl+C is pressed */
static volatile LONG stop_requested = 0;


/* ---------------------------------------------------------
   1. Windows console control handler
   --------------------------------------------------------- */

/* Handle Ctrl+C without doing cleanup inside the handler */
BOOL WINAPI ConsoleControlHandler(DWORD control_type)
{
    if (control_type == CTRL_C_EVENT ||
        control_type == CTRL_BREAK_EVENT)
    {
        InterlockedExchange(&stop_requested, 1);

        return TRUE;
    }

    return FALSE;
}


/* ---------------------------------------------------------
   2. Connection state functions
   --------------------------------------------------------- */

/* Update the connection state safely */
static void SetConnectionState(ApplicationState *state,
                               int connected)
{
    EnterCriticalSection(&state->lock);

    state->connected = connected;

    LeaveCriticalSection(&state->lock);
}


/* Read the connection state safely */
static int IsConnected(ApplicationState *state)
{
    int connected;

    EnterCriticalSection(&state->lock);

    connected = state->connected;

    LeaveCriticalSection(&state->lock);

    return connected;
}


/* ---------------------------------------------------------
   3. MQTT connection callbacks
   --------------------------------------------------------- */

/* Called when the initial connection succeeds */
void OnConnectSuccess(void *context,
                      MQTTAsync_successData *response)
{
    ApplicationState *state = (ApplicationState *)context;

    (void)response;

    SetConnectionState(state, 1);

    printf("\n[MQTT] Connected to broker successfully.\n");

    /* Notify the main thread that connection completed */
    SetEvent(state->connect_event);
}


/* Called when the initial connection fails */
void OnConnectFailure(void *context,
                      MQTTAsync_failureData *response)
{
    ApplicationState *state = (ApplicationState *)context;

    printf("\n[MQTT] Connection failed. Error: %d\n",
           response ? response->code : -1);

    SetConnectionState(state, 0);

    /* Notify the main thread that connection failed */
    SetEvent(state->connect_event);
}


/* Called when an established connection is lost */
void OnConnectionLost(void *context,
                      char *cause)
{
    ApplicationState *state = (ApplicationState *)context;

    printf("\n[MQTT] Connection lost.\n");

    if (cause != NULL)
    {
        printf("[MQTT] Reason: %s\n", cause);
    }

    SetConnectionState(state, 0);

    printf("[MQTT] Waiting for automatic reconnection...\n");
}


/* Called when automatic reconnection succeeds */
void OnReconnected(void *context,
                   char *cause)
{
    ApplicationState *state = (ApplicationState *)context;

    (void)cause;

    SetConnectionState(state, 1);

    printf("\n[MQTT] Reconnected to broker successfully.\n");
}


/* ---------------------------------------------------------
   4. MQTT message delivery callback
   --------------------------------------------------------- */

/* Called when a QoS message completes delivery */
void OnDeliveryComplete(void *context,
                        MQTTAsync_token token)
{
    (void)context;

    printf("[PUBACK] Message delivery completed. Token: %d\n",
           token);
}


/* ---------------------------------------------------------
   5. MQTT disconnect callbacks
   --------------------------------------------------------- */

/* Called when disconnection completes successfully */
void OnDisconnectSuccess(void *context,
                         MQTTAsync_successData *response)
{
    ApplicationState *state = (ApplicationState *)context;

    (void)response;

    printf("[MQTT] Disconnected successfully.\n");

    SetEvent(state->disconnect_event);
}


/* Called when disconnection fails */
void OnDisconnectFailure(void *context,
                         MQTTAsync_failureData *response)
{
    ApplicationState *state = (ApplicationState *)context;

    printf("[MQTT] Disconnect failed. Error: %d\n",
           response ? response->code : -1);

    SetEvent(state->disconnect_event);
}


/* ---------------------------------------------------------
   6. Connect to MQTT broker
   --------------------------------------------------------- */

int ConnectToBroker(MQTTAsync client,
                    ApplicationState *state)
{
    MQTTAsync_connectOptions connect_options =
        MQTTAsync_connectOptions_initializer;

    int result;

    /* Configure MQTT connection settings */
    connect_options.MQTTVersion = MQTTVERSION_3_1_1;

    connect_options.keepAliveInterval = 20;

    connect_options.cleansession = 1;

    connect_options.connectTimeout = 10;

    /* Enable automatic reconnection */
    connect_options.automaticReconnect = 1;

    connect_options.minRetryInterval = 1;

    connect_options.maxRetryInterval = 16;

    /* Initial connection success callback */
    connect_options.onSuccess = OnConnectSuccess;

    /* Initial connection failure callback */
    connect_options.onFailure = OnConnectFailure;

    /* Pass application state to both callbacks */
    connect_options.context = state;

    printf("[MQTT] Connecting to %s...\n",
           MQTT_BROKER_URI);

    /* Request connection to the broker */
    result = MQTTAsync_connect(
        client,                  /* MQTT client handle */
        &connect_options         /* Connection configuration */
    );

    if (result != MQTTASYNC_SUCCESS)
    {
        printf("[MQTT] Could not start connection. Error: %d\n",
               result);

        return 0;
    }

    /* Wait until success or failure callback runs */
    WaitForSingleObject(state->connect_event, INFINITE);

    return IsConnected(state);
}


/* ---------------------------------------------------------
   7. Publish one sensor reading
   --------------------------------------------------------- */

void PublishSensorReading(MQTTAsync client,
                          const char *topic,
                          unsigned int sensor_id)
{
    SensorReading reading;

    MQTTAsync_message message =
        MQTTAsync_message_initializer;

    char payload[128];

    int result;

    /* Generate a simulated reading */
    if (!Sensor_GenerateReading(sensor_id, &reading))
    {
        printf("[SENSOR] Failed to generate reading.\n");

        return;
    }

    /* Convert the sensor reading into JSON */
    snprintf(
        payload,
        sizeof(payload),
        "{\"sensor_id\":%u,\"value\":%.2f,\"sequence\":%lu}",
        reading.sensor_id,
        (double)reading.value,
        reading.sequence
    );

    /* Set MQTT message properties */
    message.payload = payload;

    message.payloadlen = (int)strlen(payload);

    message.qos = MQTT_QOS;

    message.retained = MQTT_RETAINED;

    /* Publish the message asynchronously */
    result = MQTTAsync_sendMessage(
        client,                  /* MQTT client handle */
        topic,                   /* Destination topic */
        &message,                /* Message and its properties */
        NULL                     /* Use registered delivery callback */
    );

    if (result == MQTTASYNC_SUCCESS)
    {
        printf("[TX] Topic: %s | Payload: %s\n",
               topic, payload);
    }
    else
    {
        printf("[TX ERROR] Could not publish to %s. Error: %d\n",
               topic, result);
    }
}
/* Handle incoming MQTT messages.
   This application only publishes, so incoming messages are unexpected. */
int OnMessageArrived(void *context,
                     char *topic_name,
                     int topic_length,
                     MQTTAsync_message *message)
{
    (void)context;
    (void)topic_length;

    printf("[MQTT] Unexpected incoming message on topic: %s\n",
           topic_name);

    /* Release memory allocated by Paho */
    MQTTAsync_freeMessage(&message);
    MQTTAsync_free(topic_name);

    /* Tell Paho that the message was handled */
    return 1;
}

/* ---------------------------------------------------------
   8. Main application
   --------------------------------------------------------- */

int main(void)
{
    MQTTAsync client = NULL;

    ApplicationState state = { 0 };

    int result;

    /* Initialize Windows synchronization */
    InitializeCriticalSection(&state.lock);

    state.connect_event = CreateEvent(
        NULL,                    /* Default security */
        TRUE,                    /* Manual-reset event */
        FALSE,                   /* Initially not signaled */
        NULL                     /* Unnamed event */
    );

    state.disconnect_event = CreateEvent(
        NULL,                    /* Default security */
        TRUE,                    /* Manual-reset event */
        FALSE,                   /* Initially not signaled */
        NULL                     /* Unnamed event */
    );

    if (state.connect_event == NULL ||
        state.disconnect_event == NULL)
    {
        printf("[ERROR] Could not create Windows events.\n");

        if (state.connect_event != NULL)
        {
            CloseHandle(state.connect_event);
        }

        if (state.disconnect_event != NULL)
        {
            CloseHandle(state.disconnect_event);
        }

        DeleteCriticalSection(&state.lock);

        return EXIT_FAILURE;
    }

    /* Initialize random number generator */
    srand((unsigned int)time(NULL));

    /* Register Ctrl+C handler */
    SetConsoleCtrlHandler(ConsoleControlHandler, TRUE);

    printf("====================================\n");
    printf("       MQTT SENSOR PUBLISHER        \n");
    printf("====================================\n");

    /* Create the asynchronous MQTT client */
    result = MQTTAsync_create(
        &client,                         /* Store client handle here */
        MQTT_BROKER_URI,                 /* MQTT broker address */
        MQTT_CLIENT_ID,                  /* Unique client ID */
        MQTTCLIENT_PERSISTENCE_NONE,     /* No disk persistence */
        NULL                             /* No persistence context */
    );

    if (result != MQTTASYNC_SUCCESS)
    {
        printf("[ERROR] MQTT client creation failed: %d\n",
               result);

        goto cleanup;
    }

    /* Register connection-loss and delivery callbacks */
    /* Register MQTT callbacks */
result = MQTTAsync_setCallbacks(
    client,                  /* MQTT client handle */
    &state,                  /* Application context */
    OnConnectionLost,        /* Connection-loss callback */
    OnMessageArrived,        /* Incoming-message callback */
    OnDeliveryComplete       /* Delivery-complete callback */
);

if (result != MQTTASYNC_SUCCESS)
{
    printf("[ERROR] Callback registration failed: %d\n", result);
    goto cleanup;
}

    /* Register callback for automatic reconnection */
    result = MQTTAsync_setConnected(
        client,                  /* MQTT client handle */
        &state,                  /* Context passed to callback */
        OnReconnected            /* Reconnection callback */
    );

    if (result != MQTTASYNC_SUCCESS)
    {
        printf("[ERROR] Reconnection callback registration failed: %d\n",
               result);

        goto cleanup;
    }

    /* Retry initial connection until successful or Ctrl+C */
    while (InterlockedCompareExchange(&stop_requested, 0, 0) == 0)
    {
        ResetEvent(state.connect_event);

        if (ConnectToBroker(client, &state))
        {
            break;
        }

        if (InterlockedCompareExchange(&stop_requested, 0, 0) != 0)
        {
            break;
        }

        printf("[MQTT] Retrying connection in 3 seconds...\n");

        Sleep(3000);
    }

    if (!IsConnected(&state))
    {
        goto cleanup;
    }

    printf("\n[APP] Publishing sensor readings every %u ms.\n",
           PUBLISH_INTERVAL_MS);

    printf("[APP] Press Ctrl+C to stop.\n\n");

    /* Main publishing loop */
    while (InterlockedCompareExchange(&stop_requested, 0, 0) == 0)
    {
        if (IsConnected(&state))
        {
            /* Publish Sensor 1 reading */
            PublishSensorReading(
                client,                  /* MQTT client handle */
                MQTT_TOPIC_1,            /* First MQTT topic */
                1                        /* Sensor ID */
            );

            /* Publish Sensor 2 reading */
            PublishSensorReading(
                client,                  /* MQTT client handle */
                MQTT_TOPIC_2,            /* Second MQTT topic */
                2                        /* Sensor ID */
            );
        }
        else
        {
            printf("[MQTT] Not connected. Skipping this cycle.\n");
        }

        /* Wait before the next publishing cycle */
        Sleep(PUBLISH_INTERVAL_MS);
    }


cleanup:

    printf("\n[APP] Starting cleanup...\n");

    /* Disconnect only if the client is connected */
    if (client != NULL && IsConnected(&state))
    {
        MQTTAsync_disconnectOptions disconnect_options =
            MQTTAsync_disconnectOptions_initializer;

        disconnect_options.timeout = 5000;

        disconnect_options.onSuccess = OnDisconnectSuccess;

        disconnect_options.onFailure = OnDisconnectFailure;

        disconnect_options.context = &state;

        ResetEvent(state.disconnect_event);

        /* Request graceful MQTT disconnection */
        result = MQTTAsync_disconnect(
            client,                      /* MQTT client handle */
            &disconnect_options          /* Disconnect configuration */
        );

        if (result == MQTTASYNC_SUCCESS)
        {
            /* Wait for disconnect completion */
            WaitForSingleObject(
                state.disconnect_event,
                6000
            );
        }
        else
        {
            printf("[MQTT] Disconnect request failed: %d\n",
                   result);
        }
    }

    /* Release the MQTT client */
    if (client != NULL)
    {
        MQTTAsync_destroy(&client);
    }

    /* Release Windows event handles */
    CloseHandle(state.connect_event);

    CloseHandle(state.disconnect_event);

    /* Release critical section */
    DeleteCriticalSection(&state.lock);

    /* Remove Ctrl+C handler */
    SetConsoleCtrlHandler(ConsoleControlHandler, FALSE);

    printf("[APP] Application stopped.\n");

    return EXIT_SUCCESS;
}
