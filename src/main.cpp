#include <raylib.h>
#include <cmath>

int main() {
    const int screenWidth = 1280;
    const int screenHeight = 720;

    InitWindow(screenWidth, screenHeight, "Intercity Power Grid Simulation");
    SetTargetFPS(60);

    Vector2 cityA = { 420.0f, 360.0f };
    Vector2 cityB = { 860.0f, 360.0f };
    float pulseProgress = 0.0f;

    while (!WindowShouldClose()) {
        pulseProgress += GetFrameTime() * 0.6f;
        if (pulseProgress > 1.0f) {
            pulseProgress -= 1.0f;
        }

        Vector2 pulsePos = {
            cityA.x + (cityB.x - cityA.x) * pulseProgress,
            cityA.y + (cityB.y - cityA.y) * pulseProgress
        };

        BeginDrawing();
        ClearBackground(Color{ 18, 22, 31, 255 });

        DrawText("INTERCITY POWER GRID SIMULATION", 40, 32, 28, RAYWHITE);
        DrawText("Raylib + Visual Studio Solution ready! Press ESC to exit.", 40, 70, 18, LIGHTGRAY);

        DrawLineEx(cityA, cityB, 4.0f, Color{ 70, 130, 180, 255 });
        DrawCircleV(pulsePos, 7.0f, GOLD);

        DrawCircleV(cityA, 28.0f, Color{ 46, 204, 113, 255 });
        DrawCircleLines(static_cast<int>(cityA.x), static_cast<int>(cityA.y), 32.0f, RAYWHITE);
        DrawText("Generator City A", static_cast<int>(cityA.x) - 70, static_cast<int>(cityA.y) + 45, 18, RAYWHITE);

        DrawCircleV(cityB, 28.0f, Color{ 52, 152, 219, 255 });
        DrawCircleLines(static_cast<int>(cityB.x), static_cast<int>(cityB.y), 32.0f, RAYWHITE);
        DrawText("Consumer City B", static_cast<int>(cityB.x) - 68, static_cast<int>(cityB.y) + 45, 18, RAYWHITE);

        DrawFPS(screenWidth - 110, 32);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
