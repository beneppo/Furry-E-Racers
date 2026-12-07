#include "FEHLCD.h"
#include "FEHKeyboard.h"
#include <stdlib.h>
#include <math.h>
#include <string>
#include "FEHUtility.h"
#include <iostream>
#include "FEHRandom.h"

#define NUM_BLOCKS 18
#define SPAWN_DEPTH 300

// These flags control whether the final racing game is unlocked in the game menu.
bool PongWin = false;
bool RunnerWin = false;
bool PlatformerWin = false;
int PongWins = 0;
int RunnerWins = 0;
int PlatformerWins = 0;
int RacerWins = 0;
double RacerTotalLapTime = 0.0;
int RacerCompletedLaps = 0;

// Shared touch-screen helpers are declared here because the game screens use them
// before their implementations appear near the bottom of this file.
void WriteLinesAt(const char *text, int x, int y);
void DrawReturnButton();
bool ReturnButtonTouched(float x, float y);

struct GameTouchState {
    bool pressed;
    bool onDPad;
    bool up;
    bool down;
    bool left;
    bool right;
    float x;
    float y;
};

struct GameTouchGesture {
    bool wasPressed;
    bool dragging;

    GameTouchGesture() : wasPressed(false), dragging(false) {}
};

bool UpdateGameTouchGesture(const GameTouchState &touch, GameTouchGesture &gesture) {
    if (!touch.pressed) {
        gesture.wasPressed = false;
        gesture.dragging = false;
        return false;
    }
    if (!gesture.wasPressed) {
        gesture.wasPressed = true;
        gesture.dragging = !touch.onDPad;
    }
    return gesture.dragging;
}

float MoveTowardWithinStep(float current, float target, float maxStep) {
    float difference = target - current;
    if (difference > maxStep) {
        return current + maxStep;
    }
    if (difference < -maxStep) {
        return current - maxStep;
    }
    return target;
}

GameTouchState ReadGameTouch() {
    GameTouchState touch;
    touch.pressed = LCD.Touch(&touch.x, &touch.y);
    touch.onDPad = touch.pressed && touch.x >= 10.0f && touch.x <= 82.0f
        && touch.y >= 161.0f && touch.y <= 233.0f;
    touch.up = touch.onDPad && touch.x >= 34.0f && touch.x <= 58.0f
        && touch.y < 185.0f;
    touch.down = touch.onDPad && touch.x >= 34.0f && touch.x <= 58.0f
        && touch.y >= 209.0f;
    touch.left = touch.onDPad && touch.x < 34.0f && touch.y >= 185.0f
        && touch.y < 209.0f;
    touch.right = touch.onDPad && touch.x >= 58.0f && touch.y >= 185.0f
        && touch.y < 209.0f;
    return touch;
}

void DrawGameDPad(bool visible = true) {
    if (!visible) {
        return;
    }

    const int buttonX[] = {34, 10, 58, 34};
    const int buttonY[] = {161, 185, 185, 209};
    const char *labels[] = {"^", "<", ">", "v"};
    LCD.SetFontScale(.5f);
    for (int i = 0; i < 4; i++) {
        LCD.SetFontColor(GRAY);
        LCD.DrawRectangle(buttonX[i], buttonY[i], 24, 24);
        LCD.SetFontColor(WHITE);
        LCD.WriteAt(labels[i], buttonX[i] + 9, buttonY[i] + 7);
    }
}

void ShowGameStartScreen(
    const char *title,
    int titleX,
    const char *instructions,
    int instructionsX) {
    LCD.Clear();
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(1);
    LCD.WriteAt(title, titleX, 100);
    LCD.SetFontScale(.5f);
    WriteLinesAt(instructions, instructionsX, 130);
    LCD.Update();
    Sleep(3000);
    LCD.Clear();
}

// Draw a result photo centered on screen, preserving its aspect ratio.
void drawResultPhoto(const char *photoPath) {
    if (photoPath == NULL || photoPath[0] == '\0') {
        return;
    }

    Tigr *sourcePhoto = tigrLoadImage(photoPath);
    if (sourcePhoto == NULL) {
        std::cerr << "Failed to load result photo: " << photoPath << std::endl;
        return;
    }

    const int maxPhotoWidth = 128;
    const int maxPhotoHeight = 128;
    float scale = 1.0f;
    if (sourcePhoto->w > maxPhotoWidth || sourcePhoto->h > maxPhotoHeight) {
        scale = (float)maxPhotoWidth / sourcePhoto->w;
        float heightScale = (float)maxPhotoHeight / sourcePhoto->h;
        if (heightScale < scale) {
            scale = heightScale;
        }
    }

    int photoWidth = (int)(sourcePhoto->w * scale + 0.5f);
    int photoHeight = (int)(sourcePhoto->h * scale + 0.5f);
    Tigr *scaledPhoto = tigrBitmap(photoWidth, photoHeight);
    if (scaledPhoto == NULL) {
        std::cerr << "Failed to resize result photo: " << photoPath << std::endl;
        tigrFree(sourcePhoto);
        return;
    }

    for (int y = 0; y < photoHeight; y++) {
        int sourceY = y * sourcePhoto->h / photoHeight;
        for (int x = 0; x < photoWidth; x++) {
            int sourceX = x * sourcePhoto->w / photoWidth;
            tigrPlot(scaledPhoto, x, y, tigrGet(sourcePhoto, sourceX, sourceY));
        }
    }
    tigrBlitAlpha(LCD.getScreen(), scaledPhoto,
        (LCD_WIDTH - photoWidth) / 2, 85,
        0, 0, photoWidth, photoHeight, 1.0f);
    tigrFree(scaledPhoto);
    tigrFree(sourcePhoto);
}

// Show a modal win screen and wait until the player taps the menu button.
void gameWin(const char *opponentName, const char *photoPath) {
    LCD.Clear();
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    std::string message = opponentName;
    message += " joins the race!";
    LCD.WriteAt(message, 60, 35);

    drawResultPhoto(photoPath);

    DrawReturnButton();

    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y)) {
            if (ReturnButtonTouched(x, y)) {
                // Wait for release so the same press cannot activate the next screen.
                while (LCD.Touch(&x, &y)) {}
                return;
            }
        }
    }
}

// Pass a photo path when one is available; use NULL to leave the photo area empty.
void gameLose(const char *opponentName, const char *photoPath) {
    LCD.Clear();
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    std::string message = "You lost to ";
    message += opponentName;
    message += "!";
    LCD.WriteAt(message, 60, 35);

    drawResultPhoto(photoPath);

    DrawReturnButton();

    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y)) {
            if (ReturnButtonTouched(x, y)) {
                // Consume the full press before returning to the calling screen.
                while (LCD.Touch(&x, &y)) {}
                return;
            }
        }
    }
}

// Draw a Pong paddle at its top-left screen coordinate.
void drawPong(int x, int y) {

    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(1);
    LCD.DrawRectangle(x, y, 3, 50);
    LCD.FillRectangle(x, y, 3, 50);
}

// The ball coordinates represent its center.
void drawBall(int xBall, int yBall) {
    LCD.DrawCircle(xBall, yBall, 2);
}

// Let the player choose an opponent mode before starting a Pong match.
int choosePongMode() {
    while (true) {
        LCD.Clear();
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(.75f);
        LCD.WriteAt("PONG MODE", 112, 35);

        LCD.SetFontScale(.5f);
        LCD.DrawRectangle(50, 80, 220, 50);
        LCD.FillRectangle(50, 80, 220, 50);
        LCD.SetFontColor(BLACK);
        LCD.WriteAt("1 Player vs Furry Adarsh", 68, 100);

        LCD.SetFontColor(WHITE);
        LCD.DrawRectangle(50, 145, 220, 50);
        LCD.FillRectangle(50, 145, 220, 50);
        LCD.SetFontColor(BLACK);
        LCD.WriteAt("2P: Player 2 uses arrows", 65, 165);
        DrawReturnButton();

        float touchX, touchY;
        if (LCD.Touch(&touchX, &touchY)) {
            bool returnPressed = ReturnButtonTouched(touchX, touchY);
            int mode = 0;
            if (50.0f <= touchX && touchX <= 270.0f
                && 80.0f <= touchY && touchY <= 130.0f) {
                mode = 1;
            } else if (50.0f <= touchX && touchX <= 270.0f
                && 145.0f <= touchY && touchY <= 195.0f) {
                mode = 2;
            }

            while (LCD.Touch(&touchX, &touchY)) {}
            if (returnPressed) {
                return 0;
            }
            if (mode != 0) {
                return mode;
            }
        }
    }
}

// Show both players' result without affecting single-player statistics.
void showPongTwoPlayerResult(int winningPlayer) {
    LCD.Clear();
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.75f);
    if (winningPlayer == 1) {
        LCD.WriteAt("PLAYER 1 WINS!", 82, 65);
        LCD.SetFontScale(.5f);
        LCD.WriteAt("Player 2 defeats Player 1.", 45, 105);
    } else {
        LCD.WriteAt("PLAYER 2 WINS!", 58, 65);
        LCD.SetFontScale(.5f);
        LCD.WriteAt("Player 2 defeats Player 1.", 70, 105);
    }
    DrawReturnButton();

    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y) && ReturnButtonTouched(x, y)) {
            while (LCD.Touch(&x, &y)) {}
            return;
        }
    }
}

// Run one complete Pong match, then set the unlock flag and show the result.
void pong() {
    int mode = choosePongMode();
    if (mode == 0) {
        return;
    }
    bool twoPlayer = mode == 2;
    const char *instructions = twoPlayer
        ? "P1: W/S, d-pad, or drag left.\n"
          "P2: arrows or drag right.\n"
          "First to 10 points wins."
        : "Move with W/S, d-pad, or drag.\n"
          "First to 10 points wins.";
    ShowGameStartScreen("PONG", 130, instructions, 40);

    // Keep the paddle, ball, and score state local to one Pong match.
    bool gameOver = false;
    int x = 10, xFurry = LCD_WIDTH - 10;
    float y = 0.0f, xBall = 220.0f, yBall = 110.0f, yFurry = 0.0f;
    float xVel, yVel;

    int playerScore = 0, furryScore = 0;

    // Keep collision dimensions in one place so collision tests match the sprites.
    const int paddleWidth = 3;
    const int paddleHeight = 50;
    const int ballRadius = 2;
    const int frameDurationMs = 16;
    const float frameScale = frameDurationMs / 30.0f;

    // Choose a small randomized initial launch, then scale it down for play speed.
    xVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;
    yVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;
    GameTouchGesture touchGesture;

    while (gameOver == false) {
        unsigned long frameStart = TimeNowMSec();
        GameTouchState touch = ReadGameTouch();
        bool dragging = UpdateGameTouchGesture(touch, touchGesture);
        LCD.Clear();

        const float paddleMoveSpeed = 6.0f * frameScale;
        // Drag targets follow the same per-frame movement limit as keys and d-pad.
        bool draggingPlayer = dragging
            && (!twoPlayer || touch.x < LCD_WIDTH / 2.0f);
        bool draggingOpponent = dragging && twoPlayer
            && touch.x >= LCD_WIDTH / 2.0f;
        if (draggingPlayer) {
            y = MoveTowardWithinStep(
                y, touch.y - paddleHeight / 2.0f, paddleMoveSpeed);
        } else {
            bool moveUp = Keyboard.isPressed(KEY_W) || (!dragging && touch.up);
            bool moveDown = Keyboard.isPressed(KEY_S) || (!dragging && touch.down);
            if (moveUp && !moveDown) {
                y -= paddleMoveSpeed;
            } else if (moveDown && !moveUp) {
                y += paddleMoveSpeed;
            }
        }

        if (y < 0) {
            y = 0;
        } else if (y > LCD_HEIGHT - paddleHeight) {
            y = LCD_HEIGHT - paddleHeight;
        }

        if (draggingOpponent) {
            yFurry = MoveTowardWithinStep(
                yFurry, touch.y - paddleHeight / 2.0f, paddleMoveSpeed);
        } else if (twoPlayer) {
            bool opponentUp = Keyboard.isPressed(KEY_UP);
            bool opponentDown = Keyboard.isPressed(KEY_DOWN);
            if (opponentUp && !opponentDown) {
                yFurry -= paddleMoveSpeed;
            } else if (opponentDown && !opponentUp) {
                yFurry += paddleMoveSpeed;
            }
        // The one-player opponent only follows the ball when it moves toward its paddle.
        } else if (xVel > 0) {
            if (yBall > (yFurry + paddleHeight / 2.0f)) {
                yFurry += 4.2f * frameScale;
            } else if (yBall < (yFurry + paddleHeight / 2.0f)) {
                yFurry -= 4.2f * frameScale;
            }
        }

        if (yFurry < 0.0f) {
            yFurry = 0.0f;
        } else if (yFurry > LCD_HEIGHT - paddleHeight) {
            yFurry = LCD_HEIGHT - paddleHeight;
        }

        // Advance the ball once per frame before testing wall and paddle contacts.
        xBall += xVel;
        yBall += yVel;

        // Clamp the center back inside the playfield before reversing vertical travel.
        if (yBall - ballRadius <= 0) {
            yBall = ballRadius;
            yVel = -yVel;
        } else if (yBall + ballRadius >= LCD_HEIGHT) {
            yBall = LCD_HEIGHT - ballRadius;
            yVel = -yVel;
        }

        // Check the ball's travel direction so a paddle collision only bounces once.
        if (xVel < 0 && xBall - ballRadius <= x + paddleWidth && xBall + ballRadius >= x && yBall + ballRadius >= y && yBall - ballRadius <= y + paddleHeight) {
            xBall = x + paddleWidth + ballRadius;
            xVel = -xVel;
        }

        if (xVel > 0 && xBall + ballRadius >= xFurry && xBall - ballRadius <= xFurry + paddleWidth && yBall + ballRadius >= yFurry && yBall - ballRadius <= yFurry + paddleHeight) {
            xBall = xFurry - ballRadius;
            xVel = -xVel;
        }

        // A point is awarded only after the whole ball has passed an opponent's edge.
        if (xBall - ballRadius > xFurry + paddleWidth) {
            playerScore++;

            // Start the next rally toward the player who just scored.
            xVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;
            yVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;

            xBall = LCD_WIDTH / 2;
            yBall = LCD_HEIGHT / 2;

            if (xVel > 0) {
                xVel = -xVel;
            }
        } else if (xBall + ballRadius < x) {
            furryScore++;

            // Start the next rally toward the opponent who just scored.
            xVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;
            yVel = -(((rand() % 6) + 15) / 3.0f) * frameScale;

            xBall = LCD_WIDTH / 2;
            yBall = LCD_HEIGHT / 2;

            if (xVel < 0) {
                xVel = -xVel;
            }
        }
        
        // Redraw the full scene and scores each frame to keep the display in sync.
        drawPong(x, y);
        drawPong(xFurry, yFurry);
        drawBall(xBall, yBall);
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(.5);
        if (twoPlayer) {
            LCD.WriteAt("Player 1:", 102, 10);
            LCD.WriteAt(playerScore, 157, 10);
            LCD.WriteAt("Player 2:", 195, 10);
            LCD.WriteAt(furryScore, 295, 10);
        } else {
            LCD.WriteAt("Player:", 110, 10);
            LCD.WriteAt(playerScore, 152, 10);
            LCD.WriteAt("Furry Adarsh:", 190, 10);
            LCD.WriteAt(furryScore, 280, 10);
        }
        DrawGameDPad(!dragging);

        LCD.Update();
        unsigned long frameElapsed = TimeNowMSec() - frameStart;
        if (frameElapsed < (unsigned long)frameDurationMs) {
            Sleep((int)(frameDurationMs - frameElapsed));
        }

        // Either player reaching ten points ends the match.
        gameOver = playerScore >= 10 || furryScore >= 10;
    }
    if (twoPlayer) {
        showPongTwoPlayerResult(playerScore >= 10 ? 1 : 2);
    } else if (playerScore >= 10) {
        PongWin = true;
        PongWins++;
        gameWin("Adarsh", "Assets/AdarshDriving.png");
    } else {
        PongWin = false;
        gameLose("Adarsh", "Assets/Adarsh.png");
    }
}

// Placeholder minigame entry point; mark it complete so the final game is available.
struct KillBlock
{
    int start_x;
    int w_radius;
    int height_diff;
};

void runner() {

/***************************************************************************************************** start instructions */

    ShowGameStartScreen(
        "Survive 30 seconds!",
        46,
        "A/D, d-pad, or drag to dodge blocks.",
        48);

/*****************************************************************************************************  end  instructions */

    int x = 160;

    int previous_x = x;
    int touch_velocity = 2;
    int delay = 1;
    
    KillBlock block[NUM_BLOCKS];
    int i;
    int j;
    int attempts;
    int new_x;
    int new_height;

    float block_move_interval = 0.025;
    int block_velocity = 3;
    float previous_time = TimeNow(); 

    bool block_start_checker = true;

    float start_time;
    
    
    
    for (i = 0; i < NUM_BLOCKS; i++)
    {
        block_start_checker = true;
        block[i].w_radius = 10;


        while (block_start_checker)
        {
            // Generate potential initial block locations
            block[i].start_x = block[i].w_radius + abs( Random.RandInt() % 300 );
            block[i].height_diff = -10 - abs(Random.RandInt() % (SPAWN_DEPTH + 1));

            block_start_checker = false;

            // check for overlap between already made blocks
            for (j = 0; j < i; j++)
            {
                    if (abs(block[i].start_x - block[j].start_x) < block[i].w_radius + block[j].w_radius + 10
                    &&  abs(block[i].height_diff - block[j].height_diff) < 37) 
                    {
                        block_start_checker = true;
                        break;
                    }
            }
        }
    }

    start_time = TimeNow();
    bool dPadWasVisible = false;
    GameTouchGesture touchGesture;
    while (true) { // main game loop
        GameTouchState touch = ReadGameTouch();
        bool dragging = UpdateGameTouchGesture(touch, touchGesture);
        previous_x = x;

/******************************************************************************************************* start player mvmt*/

    // runner character movement
        if (dragging) {
            x = (int)MoveTowardWithinStep(x, touch.x, (float)touch_velocity);
        } else if (Keyboard.isPressed(KEY_D) || touch.right) {
            if (x <= 311)
            {
                x += touch_velocity;
                if (x > 311) 
                {
                    x = previous_x;
                }
            }
        }

        else if (Keyboard.isPressed(KEY_A) || touch.left) {
            if (x >= 8)
            {
                x -= touch_velocity;
                if (x < 8)
                {
                    x = previous_x;
                }
            }
        }
        if (x < 8) {
            x = 8;
        } else if (x > 311) {
            x = 311;
        }

    LCD.SetFontColor(BLACK);
    LCD.DrawCircle(previous_x, 231, 8);
    LCD.FillCircle(previous_x, 231, 8);
    if (dragging && dPadWasVisible) {
        LCD.SetFontColor(BLACK);
        LCD.FillRectangle(10, 161, 72, 72);
        for (i = 0; i < NUM_BLOCKS; i++) {
            int top = 10 + block[i].height_diff;
            int bottom = top + 37;
            if (bottom > 161 && top < 233) {
                LCD.SetFontColor(RED);
                LCD.DrawRectangle(
                    block[i].start_x - block[i].w_radius,
                    top,
                    block[i].w_radius * 2,
                    37);
                LCD.FillRectangle(
                    block[i].start_x - block[i].w_radius,
                    top,
                    block[i].w_radius * 2,
                    37);
            }
        }
    }
    LCD.SetFontColor(GREEN);
    LCD.DrawCircle(x, 231, 8);
    LCD.FillCircle(x, 231, 8);

/*******************************************************************************************************  end  player mvmt*/

/******************************************************************************************************** start block mvmt*/

/* Kill Block Movement */
if (TimeNow() - previous_time >= block_move_interval) 
{
    for (i = 0; i < NUM_BLOCKS; i++)
    {

        // erase previous location
        LCD.SetFontColor(BLACK);

        int top = 10 + block[i].height_diff;
        int bottom = top + 37;

        if (top < 0)
        {
            top = 0;
        }

        if (bottom > 239)
        {
            bottom = 239;
        }

        if (bottom > top)
        {
            LCD.FillRectangle(block[i].start_x - block[i].w_radius, top, block[i].w_radius * 2, bottom - top);
        }

        // change height of block
        block[i].height_diff += block_velocity;

        // check if block has passed bottom of screen
        if (10 + block[i].height_diff > 239) 
        {
            block_start_checker = true;
            attempts = 0; 

            while (block_start_checker && attempts < 100)
            {
                new_x = 10 + abs(Random.RandInt() % 300); 
                new_height = -10 - abs(Random.RandInt() % (SPAWN_DEPTH + 1));
                block_start_checker = false; 

                // check for overlap with every other block
                for (j = 0; j < NUM_BLOCKS; j++) 
                {
                    if (i != j)
                    {
                        if (abs(new_x - block[j].start_x) < block[i].w_radius + block[j].w_radius + 10 && abs(new_height - block[j].height_diff) < 37 + block_velocity )
                        {
                            block_start_checker = true;
                            break;
                        }
                    }
                }


        // Assign new location if no overlap
        if (block_start_checker == false)
        {
            block[i].start_x = new_x;
            block[i].height_diff = new_height; 
        }

        attempts++;
    }
}

// redraw block at new location
if (10 + block[i].height_diff <= 239)
{
    LCD.SetFontColor(RED);
    LCD.DrawRectangle(block[i].start_x - block[i].w_radius, 10 + block[i].height_diff, block[i].w_radius*2, 37);
    LCD.FillRectangle(block[i].start_x - block[i].w_radius, 10 + block[i].height_diff, block[i].w_radius*2, 37);
}
    }
        previous_time = TimeNow();
}

/********************************************************************************************************  end  block mvmt*/

/******************************************************************************************************* start kill check */

// Check for collision between runner and every kill block
for (i = 0; i < NUM_BLOCKS; i++)
{
    // determine boundaries of block i
    int left = block[i].start_x - block[i].w_radius;
    int right = block[i].start_x + block[i].w_radius;
    int top = 10 + block[i].height_diff;
    int bottom = top + 37;

    // initially assume the closest point is the center of the circle
    int closest_x = x;
    int closest_y = 231;

    // find closest horizontal point on the block
    if (x < left)
    {
        closest_x = left;
    }
    else if (x > right)
    {
        closest_x = right;
    }

    // find closest vertical point on the block
    if (231 < top)
    {
        closest_y = top;
    }
    else if (231 > bottom)
    {
        closest_y = bottom;
    }

    // calculate distance between the circle's center and the closest point on the block
    int dx = x - closest_x;
    int dy = 231 - closest_y;

    // check if the distance is within the circle's radius
    if (dx * dx + dy * dy <= 8 * 8)
    {
        // player collided with a kill block
        RunnerWin = false;

        gameLose("Nick", "Assets/Nick.png");

        // Exit runner function
        return;
    }
}

/*******************************************************************************************************  end  kill check */

/******************************************************************************************************** start win check */

    // Check if player has survived for 30 seconds
    if (TimeNow() - start_time >= 30)
    {
        RunnerWin = true;
        RunnerWins++;

        gameWin("Nick", "Assets/NickDriving.png");
        return;
    }

/********************************************************************************************************  end  win check */
    DrawGameDPad(!dragging);
    dPadWasVisible = !dragging;
    LCD.Update();

    Sleep(delay);

    }



}

struct PlatformerPlatform {
    int x;
    int y;
    int width;
};

struct PlatformerHazard {
    int x;
    int y;
    int width;
    int height;
};

struct PlatformerLevel {
    const char *name;
    const PlatformerPlatform *platforms;
    int platformCount;
    const PlatformerHazard *hazards;
    int hazardCount;
    int goalX;
};

const PlatformerPlatform meadowPlatforms[] = {
    {0, 205, 64}, {82, 184, 55}, {151, 163, 53}, {220, 184, 40}, {274, 205, 46}
};
const PlatformerHazard meadowHazards[] = {
    {112, 168, 12, 16}, {237, 168, 12, 16}
};

const PlatformerPlatform cavePlatforms[] = {
    {0, 205, 48}, {67, 185, 48}, {133, 165, 48}, {199, 185, 48}, {265, 205, 55}
};
const PlatformerHazard caveHazards[] = {
    {82, 169, 12, 16}, {214, 169, 12, 16}
};

const PlatformerPlatform cloudPlatforms[] = {
    {0, 210, 42}, {60, 190, 48}, {124, 170, 48}, {188, 190, 48}, {252, 210, 68}
};
const PlatformerHazard cloudHazards[] = {
    {82, 174, 12, 16}, {210, 174, 12, 16}
};

const PlatformerLevel platformerLevels[] = {
    {"MEADOW", meadowPlatforms, 5, meadowHazards, 2, 297},
    {"CAVE", cavePlatforms, 5, caveHazards, 2, 288},
    {"CLOUDTOP", cloudPlatforms, 5, cloudHazards, 2, 290}
};

// Play one randomly selected course: land on platforms, avoid spikes, and reach the flag.
void platformer() {
    const int playerWidth = 12;
    const int playerHeight = 18;
    const int frameDurationMs = 16;
    const float moveSpeed = 2.3f;
    const float jumpSpeed = 7.2f;
    const float gravity = 0.38f;

    srand((unsigned int)TimeNowMSec());
    const PlatformerLevel &level = platformerLevels[rand() % 3];
    ShowGameStartScreen(
        "PLATFORMER",
        100,
        "D-pad left/right move; up jumps.\n"
        "Drag sideways; swipe up to jump.\n"
        "Stomp the eagle, avoid spikes, reach the flag.",
        28);

    float playerX = 12.0f;
    float playerY = (float)(level.platforms[0].y - playerHeight);
    float verticalSpeed = 0.0f;
    float eagleX = 135.0f;
    float eagleY = 108.0f;
    float eagleSpeed = 1.6f;
    int eagleVerticalDirection = 1;
    bool eagleDefeated = false;
    bool grounded = true;
    bool spaceWasPressed = false;
    bool won = false;
    bool lost = false;
    bool dragWasActive = false;
    float dragStartY = 0.0f;
    GameTouchGesture touchGesture;

    while (!won && !lost) {
        unsigned long frameStart = TimeNowMSec();
        GameTouchState touch = ReadGameTouch();
        bool dragging = UpdateGameTouchGesture(touch, touchGesture);
        bool dragJump = false;
        if (dragging) {
            if (!dragWasActive) {
                dragStartY = touch.y;
            } else {
                dragJump = touch.y < dragStartY - 24.0f;
            }
            dragWasActive = true;
        } else {
            dragWasActive = false;
        }
        bool spacePressed = Keyboard.isPressed(KEY_SPACE)
            || (!dragging && touch.up) || dragJump;

        if (!eagleDefeated) {
            eagleX += eagleSpeed;
            if (eagleX < 35.0f || eagleX > LCD_WIDTH - 57.0f) {
                eagleSpeed = -eagleSpeed;
            }
            eagleY += eagleVerticalDirection * 0.35f;
            if (eagleY < 96.0f || eagleY > 122.0f) {
                eagleVerticalDirection = -eagleVerticalDirection;
            }
        }

        if (dragging) {
            playerX = MoveTowardWithinStep(
                playerX, touch.x - playerWidth / 2.0f, moveSpeed);
        } else {
            bool moveLeft = Keyboard.isPressed(KEY_A) || touch.left;
            bool moveRight = Keyboard.isPressed(KEY_D) || touch.right;
            if (moveLeft && !moveRight) {
                playerX -= moveSpeed;
            } else if (moveRight && !moveLeft) {
                playerX += moveSpeed;
            }
        }
        if (playerX < 0.0f) {
            playerX = 0.0f;
        } else if (playerX > LCD_WIDTH - playerWidth) {
            playerX = LCD_WIDTH - playerWidth;
        }

        if (spacePressed && !spaceWasPressed && grounded) {
            verticalSpeed = -jumpSpeed;
            grounded = false;
        }
        spaceWasPressed = spacePressed;

        float previousY = playerY;
        verticalSpeed += gravity;
        playerY += verticalSpeed;
        grounded = false;
        if (verticalSpeed >= 0.0f) {
            for (int i = 0; i < level.platformCount; i++) {
                const PlatformerPlatform &platform = level.platforms[i];
                bool overlapsHorizontally = playerX + playerWidth > platform.x
                    && playerX < platform.x + platform.width;
                bool crossedPlatformTop = previousY + playerHeight <= platform.y
                    && playerY + playerHeight >= platform.y;
                if (overlapsHorizontally && crossedPlatformTop) {
                    playerY = (float)(platform.y - playerHeight);
                    verticalSpeed = 0.0f;
                    grounded = true;
                    break;
                }
            }
        }

        if (playerY > LCD_HEIGHT) {
            lost = true;
        }

        const int eagleWidth = 22;
        const int eagleHeight = 14;
        bool overlapsEagle = !eagleDefeated
            && playerX + playerWidth > eagleX
            && playerX < eagleX + eagleWidth
            && playerY + playerHeight > eagleY
            && playerY < eagleY + eagleHeight;
        bool stompedEagle = overlapsEagle && verticalSpeed > 0.0f
            && previousY + playerHeight <= eagleY + eagleHeight / 2
            && playerY + playerHeight >= eagleY;
        if (stompedEagle) {
            eagleDefeated = true;
            playerY = eagleY - playerHeight;
            verticalSpeed = -5.0f;
            grounded = false;
        } else if (overlapsEagle) {
            lost = true;
        }

        for (int i = 0; i < level.hazardCount && !lost; i++) {
            const PlatformerHazard &hazard = level.hazards[i];
            bool overlapsHazard = playerX + playerWidth > hazard.x
                && playerX < hazard.x + hazard.width
                && playerY + playerHeight > hazard.y
                && playerY < hazard.y + hazard.height;
            if (overlapsHazard) {
                lost = true;
            }
        }

        if (playerX + playerWidth >= level.goalX && grounded) {
            won = true;
        }

        LCD.Clear(BLACK);
        LCD.SetFontColor(DARKBLUE);
        LCD.FillRectangle(0, 0, LCD_WIDTH, LCD_HEIGHT);
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(.5f);
        LCD.FillRectangle(0, 0, LCD_WIDTH, 22);
        LCD.WriteAt("LEVEL:", 8, 6);
        LCD.WriteAt(level.name, 52, 6);
        LCD.WriteAt("UP/SWIPE JUMP", 224, 6);

        for (int i = 0; i < level.platformCount; i++) {
            const PlatformerPlatform &platform = level.platforms[i];
            int platformHeight = platform.y >= 200
                ? LCD_HEIGHT - platform.y : 14;
            LCD.SetFontColor(BROWN);
            LCD.FillRectangle(platform.x, platform.y, platform.width, platformHeight);
            LCD.SetFontColor(GREEN);
            LCD.FillRectangle(platform.x, platform.y, platform.width, 4);
        }

        for (int i = 0; i < level.hazardCount; i++) {
            const PlatformerHazard &hazard = level.hazards[i];
            LCD.SetFontColor(RED);
            for (int spike = 0; spike < 3; spike++) {
                int left = hazard.x + spike * (hazard.width / 3);
                LCD.DrawLine(left, hazard.y + hazard.height,
                    left + hazard.width / 6, hazard.y);
                LCD.DrawLine(left + hazard.width / 6, hazard.y,
                    left + hazard.width / 3, hazard.y + hazard.height);
            }
        }

        if (!eagleDefeated) {
            int birdX = (int)eagleX;
            int birdY = (int)eagleY;
            LCD.SetFontColor(BROWN);
            LCD.FillRectangle(birdX + 4, birdY + 4, 13, 7);
            LCD.FillCircle(birdX + 17, birdY + 5, 4);
            LCD.DrawLine(birdX + 3, birdY + 6, birdX, birdY + 2);
            LCD.DrawLine(birdX + 3, birdY + 7, birdX, birdY + 12);
            LCD.SetFontColor(YELLOW);
            LCD.FillRectangle(birdX + 20, birdY + 4, 4, 3);
            LCD.SetFontColor(WHITE);
            LCD.FillCircle(birdX + 18, birdY + 4, 1);
            LCD.SetFontColor(BLACK);
            LCD.FillCircle(birdX + 18, birdY + 4, 1);
            LCD.SetFontColor(WHITE);
            if ((int)eagleX % 12 < 6) {
                LCD.DrawLine(birdX + 8, birdY + 5, birdX + 12, birdY);
                LCD.DrawLine(birdX + 12, birdY, birdX + 16, birdY + 5);
            } else {
                LCD.DrawLine(birdX + 8, birdY + 7, birdX + 12, birdY + 12);
                LCD.DrawLine(birdX + 12, birdY + 12, birdX + 16, birdY + 7);
            }
        }

        LCD.SetFontColor(WHITE);
        LCD.DrawLine(level.goalX, 145, level.goalX, 204);
        LCD.SetFontColor(YELLOW);
        LCD.FillRectangle(level.goalX + 1, 145, 17, 12);
        LCD.SetFontColor(WHITE);
        LCD.DrawRectangle((int)playerX, (int)playerY, playerWidth, playerHeight);
        LCD.SetFontColor(RED);
        LCD.FillRectangle((int)playerX + 2, (int)playerY, playerWidth - 4, 5);
        LCD.SetFontColor(BLUE);
        LCD.FillRectangle((int)playerX + 1, (int)playerY + 5, playerWidth - 2, playerHeight - 5);

        DrawGameDPad(!dragging);
        LCD.Update();
        unsigned long frameElapsed = TimeNowMSec() - frameStart;
        if (frameElapsed < (unsigned long)frameDurationMs) {
            Sleep((int)(frameDurationMs - frameElapsed));
        }
    }

    PlatformerWin = won;
    if (won) {
        PlatformerWins++;
        gameWin("Dr. Casale", "Assets/CasaleDriving.png");
    } else {
        gameLose("Dr. Casale", "Assets/Casale.png");
    }
}

struct RacerPoint {
    // Control points define the rough layout before spline interpolation.
    float x;
    float y;
};

struct RacerTrack {
    // Each named circuit keeps its own control-point list.
    const char *name;
    const RacerPoint *points;
    int pointCount;
};

struct RacerPathPoint {
    float x;              // Sampled centerline position in screen coordinates.
    float y;
    float distance;       // Accumulated route distance from the start/finish.
    float normalX;         // Unit vector perpendicular to the route tangent.
    float normalY;
    float corner;         // Normalized bend severity used by speed and AI decisions.
    float wallNegative;   // Barrier offset on the negative-normal side; zero means absent.
    float wallPositive;   // Barrier offset on the positive-normal side; zero means absent.
};

struct RacerPosition {
    float x;              // Position after applying the selected lane offset.
    float y;
    float tangentX;       // Direction the car faces along the route.
    float tangentY;
    float corner;         // Interpolated bend severity at this route distance.
};

struct RacerProjection {
    float distance;       // Route distance of the closest permitted projection.
    float lateral;        // Signed distance from the centerline along its normal.
    float corner;         // Bend severity at the projected position.
};

// Hand-authored circuit outlines; buildRacerPath smooths these points into roads.
const RacerPoint monzaPoints[] = {
    {160, 183}, {105, 182}, {70, 169}, {52, 147}, {48, 112},
    {52, 77}, {70, 57}, {105, 50}, {132, 50}, {150, 50},
    {164, 40}, {174, 27}, {200, 25}, {228, 31}, {246, 44},
    {260, 62}, {268, 77}, {285, 95}, {282, 125}, {268, 150}, {250, 172},
    {220, 182}
};

const RacerPoint monacoPoints[] = {
    {160, 185}, {105, 185}, {75, 178}, {55, 162}, {48, 137},
    {50, 111}, {64, 91}, {88, 77}, {120, 69}, {145, 67},
    {158, 59}, {170, 42}, {195, 40}, {218, 47}, {235, 63},
    {248, 96}, {282, 132}, {270, 147}, {255, 170}, {225, 183}
};

const RacerPoint cotaPoints[] = {
    {160, 184}, {110, 184}, {80, 176}, {60, 160}, {50, 137},
    {52, 109}, {66, 85}, {90, 66}, {120, 54}, {155, 48},
    {170, 39}, {190, 27}, {218, 29}, {240, 40}, {256, 58},
    {266, 82}, {287, 118}, {276, 140}, {268, 156}, {248, 175},
    {220, 183}
};

float catmullRom(float p0, float p1, float p2, float p3, float t) {
    // Evaluate a Catmull-Rom spline between p1 and p2. p0/p3 shape the
    // endpoint tangents, and t ranges from 0 at p1 toward 1 at p2.
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * (2.0f * p1 + (-p0 + p2) * t
        + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
        + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

void buildRacerPath(const RacerTrack &track, RacerPathPoint path[], int &pathCount, float &totalLength) {
    // Sample one closed spline for consistent racing, steering, and rendering.
    // A fixed sample count gives every circuit the same geometry resolution.
    const int samplesPerSegment = 8;
    pathCount = track.pointCount * samplesPerSegment;

    // Treat the control-point list as closed by wrapping neighbor indices at its ends.
    for (int i = 0; i < track.pointCount; i++) {
        int previous = (i + track.pointCount - 1) % track.pointCount;
        int next = (i + 1) % track.pointCount;
        int nextNext = (i + 2) % track.pointCount;

        for (int sample = 0; sample < samplesPerSegment; sample++) {
            // t moves from the current control point toward the next, excluding t == 1
            // because that endpoint is the first sample of the following segment.
            float t = (float)sample / samplesPerSegment;
            int index = i * samplesPerSegment + sample;
            path[index].x = catmullRom(track.points[previous].x, track.points[i].x,
                                      track.points[next].x, track.points[nextNext].x, t);
            // Shift the circuit downward to leave room for the HUD at the top.
            path[index].y = catmullRom(track.points[previous].y, track.points[i].y,
                                      track.points[next].y, track.points[nextNext].y, t) + 20.0f;
        }
    }

    // Store cumulative distances so cars can move and compare progress in route units.
    // The final segment back to sample zero is included in totalLength.
    totalLength = 0.0f;
    // Estimate a tangent from points on both sides, then rotate it to get a normal.
    for (int i = 0; i < pathCount; i++) {
        int next = (i + 1) % pathCount;
        path[i].distance = totalLength;
        float dx = path[next].x - path[i].x;
        float dy = path[next].y - path[i].y;
        totalLength += sqrt(dx * dx + dy * dy);
    }

    for (int i = 0; i < pathCount; i++) {
        int previous = (i + pathCount - 1) % pathCount;
        int next = (i + 1) % pathCount;
        float beforeX = path[i].x - path[previous].x;
        float beforeY = path[i].y - path[previous].y;
        float afterX = path[next].x - path[i].x;
        float afterY = path[next].y - path[i].y;
        float tangentX = path[next].x - path[previous].x;
        float tangentY = path[next].y - path[previous].y;
        float tangentLength = sqrt(tangentX * tangentX + tangentY * tangentY);
        float beforeLength = sqrt(beforeX * beforeX + beforeY * beforeY);
        float afterLength = sqrt(afterX * afterX + afterY * afterY);

        // Rotate the tangent 90 degrees and normalize it to get the road's side axis.
        path[i].normalX = -tangentY / tangentLength;
        path[i].normalY = tangentX / tangentLength;

        // Cross-product sign identifies turn direction; atan2(cross, dot) gives its angle.
        float cross = beforeX * afterY - beforeY * afterX;
        float dot = beforeX * afterX + beforeY * afterY;
        float turn = fabs(atan2(cross, dot));
        // Curvature is heading change per unit distance, so tighter turns score higher.
        float curvature = turn / ((beforeLength + afterLength) / 2.0f);
        // Scale curvature into a convenient 0..1 difficulty value for driving logic.
        path[i].corner = curvature * 18.0f;
        // Cap the value so downstream speed formulas have a known 0..1 range.
        if (path[i].corner > 1.0f) {
            path[i].corner = 1.0f;
        }
    }

    // Offset guardrails from the road, curving or omitting them where needed.
    // Begin with walls outside the road; tight inside bends may need a smaller offset.
    const float wallHalfWidth = 26.0f;
    const float minimumWallOffset = 20.0f;
    const float roadClearance = 14.0f;
    const float wallClearance = 10.0f;
    // Move walls inward if they would intrude into another part of the track.
    for (int i = 0; i < pathCount; i++) {
        int previous = (i + pathCount - 1) % pathCount;
        int next = (i + 1) % pathCount;
        float beforeX = path[i].x - path[previous].x;
        float beforeY = path[i].y - path[previous].y;
        float afterX = path[next].x - path[i].x;
        float afterY = path[next].y - path[i].y;
        float beforeLength = sqrt(beforeX * beforeX + beforeY * beforeY);
        float afterLength = sqrt(afterX * afterX + afterY * afterY);
        float cross = beforeX * afterY - beforeY * afterX;
        float dot = beforeX * afterX + beforeY * afterY;
        float turn = fabs(atan2(cross, dot));
        // Approximate bend radius from the change in heading across adjacent samples.
        float radius = turn > 0.001f
            ? ((beforeLength + afterLength) / 2.0f) / turn
            : wallHalfWidth + 2.0f;
        // Keep a small margin between the inside wall and the curve center;
        // a radius too small for a safe barrier is represented by no wall.
        float innerWall = radius >= minimumWallOffset + 2.0f
            ? fmin(wallHalfWidth, radius - 2.0f)
            : 0.0f;

        path[i].wallNegative = wallHalfWidth;
        path[i].wallPositive = wallHalfWidth;
        // Only the inside barrier needs to move inward to fit a tight corner.
        if (cross > 0.0f) {
            path[i].wallPositive = innerWall;
        } else if (cross < 0.0f) {
            path[i].wallNegative = innerWall;
        }
    }

    // Remove a wall point when nearby guardrails would collide.
    for (int i = 0; i < pathCount; i++) {
        for (int side = -1; side <= 1; side += 2) {
            float &wallOffset = side < 0
                ? path[i].wallNegative : path[i].wallPositive;
            while (wallOffset >= minimumWallOffset) {
                float wallX = path[i].x
                    + path[i].normalX * side * wallOffset;
                float wallY = path[i].y
                    + path[i].normalY * side * wallOffset;
                bool overlapsRoad = false;
                for (int j = 0; j < pathCount; j++) {
                    // Use the shorter wrapped route separation for this closed circuit.
                    float routeGap = fabs(path[j].distance - path[i].distance);
                    if (routeGap > totalLength / 2.0f) {
                        routeGap = totalLength - routeGap;
                    }
                    // Adjacent samples are parts of the same continuous wall/road,
                    // not a separate section that should trigger the overlap test.
                    if (routeGap < 18.0f) {
                        continue;
                    }
                    float dx = wallX - path[j].x;
                    float dy = wallY - path[j].y;
                    if (dx * dx + dy * dy < roadClearance * roadClearance) {
                        overlapsRoad = true;
                        break;
                    }
                }
                if (!overlapsRoad) {
                    break;
                }
                // Search inward in small increments; omit the barrier if no safe
                // location remains beyond the minimum offset.
                wallOffset -= 1.0f;
            }
            if (wallOffset < minimumWallOffset) {
                wallOffset = 0.0f;
            }
        }
    }

    for (int i = 0; i < pathCount; i++) {
        for (int side = -1; side <= 1; side += 2) {
            float &wallOffset = side < 0
                ? path[i].wallNegative : path[i].wallPositive;
            if (wallOffset == 0.0f) {
                continue;
            }
            float wallX = path[i].x
                + path[i].normalX * side * wallOffset;
            float wallY = path[i].y
                + path[i].normalY * side * wallOffset;
            bool overlapsWall = false;
            for (int j = 0; j < pathCount && !overlapsWall; j++) {
                // Compare only non-neighboring route sections to catch self-crossings.
                float routeGap = fabs(path[j].distance - path[i].distance);
                if (routeGap > totalLength / 2.0f) {
                    routeGap = totalLength - routeGap;
                }
                if (routeGap < 18.0f) {
                    continue;
                }
                for (int otherSide = -1; otherSide <= 1; otherSide += 2) {
                    float otherOffset = otherSide < 0
                        ? path[j].wallNegative : path[j].wallPositive;
                    if (otherOffset == 0.0f) {
                        continue;
                    }
                    float otherX = path[j].x
                        + path[j].normalX * otherSide * otherOffset;
                    float otherY = path[j].y
                        + path[j].normalY * otherSide * otherOffset;
                    float dx = wallX - otherX;
                    float dy = wallY - otherY;
                    if (dx * dx + dy * dy < wallClearance * wallClearance) {
                        overlapsWall = true;
                        break;
                    }
                }
            }
            // If moving a wall is not sufficient, leave a gap rather than draw
            // intersecting barriers across the track.
            if (overlapsWall) {
                wallOffset = 0.0f;
            }
        }
    }
}

RacerPosition getRacerPosition(const RacerPathPoint path[], int pathCount, float totalLength, float distance, float lane) {
    // Wrap distance around the circuit, then offset from its centerline by lane.
    // Convert any lap count or negative distance into one circuit's range.
    distance = fmod(distance, totalLength);
    if (distance < 0.0f) {
        distance += totalLength;
    }

    // Find the two samples surrounding the requested distance for interpolation.
    int index = 0;
    while (index < pathCount - 1 && path[index + 1].distance <= distance) {
        index++;
    }
    int next = (index + 1) % pathCount;
    float endDistance = next == 0 ? totalLength : path[next].distance;
    float segmentLength = endDistance - path[index].distance;
    float t = segmentLength > 0.0f
        ? (distance - path[index].distance) / segmentLength
        : 0.0f;

    // Interpolate the normal too, then normalize it to preserve lane width.
    float normalX = path[index].normalX
        + (path[next].normalX - path[index].normalX) * t;
    float normalY = path[index].normalY
        + (path[next].normalY - path[index].normalY) * t;
    float normalLength = sqrt(normalX * normalX + normalY * normalY);
    normalX /= normalLength;
    normalY /= normalLength;

    RacerPosition position;
    // Lane is expressed from 0 (one side) to 1 (the other); 0.5 is center.
    position.x = path[index].x + (path[next].x - path[index].x) * t
        + normalX * (0.5f - lane) * 26.0f;
    position.y = path[index].y + (path[next].y - path[index].y) * t
        + normalY * (0.5f - lane) * 26.0f;
    position.tangentX = normalY;
    position.tangentY = -normalX;
    position.corner = path[index].corner
        + (path[next].corner - path[index].corner) * t;
    return position;
}

RacerProjection projectRacerOntoTrack(const RacerPathPoint path[], int pathCount, float x, float y, float referenceDistance, float totalLength) {
    // Segment projection keeps progress smooth and avoids snapping to nearby turns.
    // Restrict projection to nearby progress so close parallel track sections
    // cannot make the car appear to jump ahead or backward around the circuit.
    const float searchWindow = 20.0f;
    referenceDistance = fmod(referenceDistance, totalLength);
    if (referenceDistance < 0.0f) {
        referenceDistance += totalLength;
    }

    int closest = -1;
    float closestT = 0.0f;
    float closestRouteDistance = 0.0f;
    float closestDistanceSquared = -1.0f;
    for (int i = 0; i < pathCount; i++) {
        int next = (i + 1) % pathCount;
        float segmentLength = next == 0
            ? totalLength - path[i].distance
            : path[next].distance - path[i].distance;
        float segmentX = path[next].x - path[i].x;
        float segmentY = path[next].y - path[i].y;
        float segmentLengthSquared = segmentX * segmentX + segmentY * segmentY;
        // Dot product finds the nearest point on the segment's infinite line;
        // clamping t makes that point lie on the finite segment itself.
        float t = ((x - path[i].x) * segmentX + (y - path[i].y) * segmentY)
            / segmentLengthSquared;
        if (t < 0.0f) {
            t = 0.0f;
        } else if (t > 1.0f) {
            t = 1.0f;
        }

        float routeDistance = path[i].distance + t * segmentLength;
        float progressDifference = routeDistance - referenceDistance;
        // Normalize around the start/finish so nearby points across the seam
        // are considered close rather than almost one full lap apart.
        if (progressDifference > totalLength / 2.0f) {
            progressDifference -= totalLength;
        } else if (progressDifference < -totalLength / 2.0f) {
            progressDifference += totalLength;
        }
        if (fabs(progressDifference) > searchWindow) {
            continue;
        }

        float projectedX = path[i].x + segmentX * t;
        float projectedY = path[i].y + segmentY * t;
        float dx = x - projectedX;
        float dy = y - projectedY;
        float distanceSquared = dx * dx + dy * dy;
        if (closest < 0
            || distanceSquared < closestDistanceSquared) {
            closest = i;
            closestT = t;
            closestRouteDistance = routeDistance;
            closestDistanceSquared = distanceSquared;
        }
    }

    // Keep a deterministic fallback in case no segment falls inside the window.
    if (closest < 0) {
        closest = 0;
        closestT = 0.0f;
        closestRouteDistance = path[0].distance;
    }

    int next = (closest + 1) % pathCount;
    float normalX = path[closest].normalX
        + (path[next].normalX - path[closest].normalX) * closestT;
    float normalY = path[closest].normalY
        + (path[next].normalY - path[closest].normalY) * closestT;
    float normalLength = sqrt(normalX * normalX + normalY * normalY);
    normalX /= normalLength;
    normalY /= normalLength;
    float projectedX = path[closest].x
        + (path[next].x - path[closest].x) * closestT;
    float projectedY = path[closest].y
        + (path[next].y - path[closest].y) * closestT;

    RacerProjection projection;
    projection.distance = closestRouteDistance;
    // The signed dot product indicates which side of the road the car occupies.
    projection.lateral = (x - projectedX) * normalX
        + (y - projectedY) * normalY;
    projection.corner = path[closest].corner
        + (path[next].corner - path[closest].corner) * closestT;
    return projection;
}

bool isRacerEntirelyOffTrack(const RacerPathPoint path[], int pathCount, float x, float y, float heading, float referenceDistance, float lapLength) {
    const float roadHalfWidth = 13.0f;
    const float tangentX = cos(heading);
    const float tangentY = sin(heading);
    const float sideX = -tangentY;
    const float sideY = tangentX;
    const float forwardCorners[] = {-5.7f, 6.1f};
    const float sideCorners[] = {-5.2f, 5.2f};

    for (int forwardIndex = 0; forwardIndex < 2; forwardIndex++) {
        for (int sideIndex = 0; sideIndex < 2; sideIndex++) {
            float cornerX = x + tangentX * forwardCorners[forwardIndex]
                            + sideX * sideCorners[sideIndex];
            float cornerY = y + tangentY * forwardCorners[forwardIndex]
                            + sideY * sideCorners[sideIndex];
            RacerProjection cornerProjection = projectRacerOntoTrack(
                path, pathCount, cornerX, cornerY,
                referenceDistance, lapLength);
            if (fabs(cornerProjection.lateral) <= roadHalfWidth) {
                return false;
            }
        }
    }

    return true;
}

void drawRacerTrack(const RacerPathPoint path[], int pathCount, const RacerTrack &track) {
    const float roadHalfWidth = 13.0f;
    LCD.Clear(DARKGREEN);

    // Draw the road surface and edges first; curbs and walls sit outside it.
    LCD.SetFontColor(DARKGRAY);
    for (int i = 0; i < pathCount; i++) {
        LCD.DrawLine((int)(path[i].x - path[i].normalX * roadHalfWidth),
                     (int)(path[i].y - path[i].normalY * roadHalfWidth),
                     (int)(path[i].x + path[i].normalX * roadHalfWidth),
                     (int)(path[i].y + path[i].normalY * roadHalfWidth));
    }

    for (int i = 0; i < pathCount; i++) {
        int next = (i + 1) % pathCount;
        LCD.SetFontColor(WHITE);
        LCD.DrawLine((int)(path[i].x - path[i].normalX * roadHalfWidth),
                     (int)(path[i].y - path[i].normalY * roadHalfWidth),
                     (int)(path[next].x - path[next].normalX * roadHalfWidth),
                     (int)(path[next].y - path[next].normalY * roadHalfWidth));
        LCD.DrawLine((int)(path[i].x + path[i].normalX * roadHalfWidth),
                     (int)(path[i].y + path[i].normalY * roadHalfWidth),
                     (int)(path[next].x + path[next].normalX * roadHalfWidth),
                     (int)(path[next].y + path[next].normalY * roadHalfWidth));

        // Alternate red/white curb segments to make road edges easier to read.
        if (i % 5 == 0) {
            unsigned int curbColor = (i / 5) % 2 == 0 ? RED : WHITE;
            LCD.SetFontColor(curbColor);
            for (int j = 0; j < 5; j++) {
                int current = (i + j) % pathCount;
                int following = (current + 1) % pathCount;
                LCD.DrawLine(
                    (int)(path[current].x - path[current].normalX * 15.0f),
                    (int)(path[current].y - path[current].normalY * 15.0f),
                    (int)(path[following].x - path[following].normalX * 15.0f),
                    (int)(path[following].y - path[following].normalY * 15.0f));
                LCD.DrawLine(
                    (int)(path[current].x + path[current].normalX * 15.0f),
                    (int)(path[current].y + path[current].normalY * 15.0f),
                    (int)(path[following].x + path[following].normalX * 15.0f),
                    (int)(path[following].y + path[following].normalY * 15.0f));
            }
        }

        // Center-line dashes are drawn less frequently than the path samples.
        if (i % 12 == 0) {
            LCD.SetFontColor(WHITE);
            for (int j = 0; j < 4; j++) {
                int current = (i + j) % pathCount;
                int following = (current + 1) % pathCount;
                LCD.DrawLine((int)path[current].x, (int)path[current].y,
                             (int)path[following].x, (int)path[following].y);
            }
        }
    }

    // Render only connected wall samples; a zero offset intentionally creates a gap.
    LCD.SetFontColor(DARKGRAY);
    for (int i = 0; i < pathCount; i++) {
        int next = (i + 1) % pathCount;
        if (path[i].wallNegative > 0.0f
            && path[next].wallNegative > 0.0f) {
            LCD.DrawLine(
                (int)(path[i].x - path[i].normalX * path[i].wallNegative),
                (int)(path[i].y - path[i].normalY * path[i].wallNegative),
                (int)(path[next].x - path[next].normalX * path[next].wallNegative),
                (int)(path[next].y - path[next].normalY * path[next].wallNegative));
        }
        if (path[i].wallPositive > 0.0f
            && path[next].wallPositive > 0.0f) {
            LCD.DrawLine(
                (int)(path[i].x + path[i].normalX * path[i].wallPositive),
                (int)(path[i].y + path[i].normalY * path[i].wallPositive),
                (int)(path[next].x + path[next].normalX * path[next].wallPositive),
                (int)(path[next].y + path[next].normalY * path[next].wallPositive));
        }

        // Add occasional red barrier markings without making every wall segment busy.
        if (i % 16 == 0) {
            LCD.SetFontColor(RED);
            for (int j = 0; j < 4; j++) {
                int current = (i + j) % pathCount;
                int following = (current + 1) % pathCount;
                if (path[current].wallNegative > 0.0f
                    && path[following].wallNegative > 0.0f) {
                    LCD.DrawLine(
                        (int)(path[current].x
                              - path[current].normalX * path[current].wallNegative),
                        (int)(path[current].y
                              - path[current].normalY * path[current].wallNegative),
                        (int)(path[following].x
                              - path[following].normalX * path[following].wallNegative),
                        (int)(path[following].y
                              - path[following].normalY * path[following].wallNegative));
                }
                if (path[current].wallPositive > 0.0f
                    && path[following].wallPositive > 0.0f) {
                    LCD.DrawLine(
                        (int)(path[current].x
                              + path[current].normalX * path[current].wallPositive),
                        (int)(path[current].y
                              + path[current].normalY * path[current].wallPositive),
                        (int)(path[following].x
                              + path[following].normalX * path[following].wallPositive),
                        (int)(path[following].y
                              + path[following].normalY * path[following].wallPositive));
                }
            }
        }
    }

    LCD.SetFontColor(WHITE);
    // A checker pattern across the road marks the start/finish line.
    for (int stripe = 0; stripe < 13; stripe++) {
        float inner = -roadHalfWidth + stripe * 2.0f;
        float outer = inner + 2.0f;
        LCD.SetFontColor(stripe % 2 == 0 ? WHITE : BLACK);
        LCD.DrawLine(
            (int)(path[0].x + path[0].normalX * inner),
            (int)(path[0].y + path[0].normalY * inner),
            (int)(path[0].x + path[0].normalX * outer),
            (int)(path[0].y + path[0].normalY * outer));
    }

    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5f);
    LCD.WriteAt(track.name, 10, 8);
}

// Draw a top-down car around its center, with heading measured in radians.
void drawRacerCar(float x, float y, float heading, unsigned int color) {
    float tangentX = cos(heading);
    float tangentY = sin(heading);
    float sideX = -tangentY;
    float sideY = tangentX;
    // Use local coordinates to rotate the F1 silhouette with the car's heading.
    auto drawLocalLine = [&](float forward1, float side1,
                             float forward2, float side2) {
        LCD.DrawLine(
            (int)(x + tangentX * forward1 + sideX * side1),
            (int)(y + tangentY * forward1 + sideY * side1),
            (int)(x + tangentX * forward2 + sideX * side2),
            (int)(y + tangentY * forward2 + sideY * side2));
    };

    // Tires are drawn first so the colored chassis can cover their inner edges.
    LCD.SetFontColor(BLACK);
    for (int axle = 0; axle < 2; axle++) {
        float forward = axle == 0 ? -3.0f : 3.2f;
        for (int side = -1; side <= 1; side += 2) {
            float wheelSide = side * 3.0f;
            for (int stripe = -2; stripe <= 2; stripe++) {
                float wheelForward = forward + stripe * 0.3f;
                drawLocalLine(wheelForward, wheelSide - 0.75f,
                              wheelForward, wheelSide + 0.75f);
            }
        }
    }

    // Vary the body's width along its length to form a tapered nose and sidepods.
    LCD.SetFontColor(color);
    for (int slice = 0; slice <= 23; slice++) {
        float forward = -5.0f + slice * 0.5f;
        float halfWidth;
        if (forward < -3.5f) {
            halfWidth = 1.6f;
        } else if (forward < -1.5f) {
            halfWidth = 2.3f;
        } else if (forward < 1.5f) {
            halfWidth = 1.5f;
        } else if (forward < 3.5f) {
            halfWidth = 2.3f;
        } else if (forward < 5.0f) {
            halfWidth = 1.5f - (forward - 3.5f) * 0.45f;
        } else {
            halfWidth = 0.85f - (forward - 5.0f) * 0.35f;
        }
        drawLocalLine(forward, -halfWidth, forward, halfWidth);
    }

    // Add front and rear wings across the full width of the car.
    LCD.SetFontColor(color);
    drawLocalLine(-5.7f, -5.2f, -5.7f, 5.2f);
    drawLocalLine(-4.8f, -5.2f, -4.8f, 5.2f);
    drawLocalLine(-5.7f, -5.2f, -4.8f, -5.2f);
    drawLocalLine(-5.7f, 5.2f, -4.8f, 5.2f);
    drawLocalLine(5.2f, -4.5f, 5.2f, 4.5f);
    drawLocalLine(6.1f, -4.5f, 6.1f, 4.5f);
    drawLocalLine(5.2f, -4.5f, 6.1f, -4.5f);
    drawLocalLine(5.2f, 4.5f, 6.1f, 4.5f);

    // The cockpit and helmet sit on top of the chassis.
    LCD.SetFontColor(BLACK);
    for (int slice = 0; slice <= 8; slice++) {
        float forward = -0.5f + slice * 0.25f;
        float normalized = (forward - 0.5f) / 1.5f;
        float halfWidth = 0.9f * sqrt(1.0f - normalized * normalized);
        drawLocalLine(forward, -halfWidth, forward, halfWidth);
    }

    float helmetX = x + tangentX * 0.5f;
    float helmetY = y + tangentY * 0.5f;
    LCD.SetFontColor(WHITE);
    LCD.FillCircle((int)helmetX, (int)helmetY, 1);
    LCD.SetFontColor(BLACK);
    drawLocalLine(1.1f, -0.5f, 1.1f, 0.5f);
}

// Redraw the grid and lights during the countdown; lightsOn selects lit lamps.
void drawRacerStartLights(const RacerPathPoint path[], int pathCount, const RacerTrack &track, const RacerPosition &playerStart, const RacerPosition aiPositions[], const unsigned int aiColors[], int lightsOn) {
    drawRacerTrack(path, pathCount, track);
    drawRacerCar(playerStart.x, playerStart.y, atan2(playerStart.tangentY, playerStart.tangentX), RED);
    for (int i = 0; i < 3; i++) {
        drawRacerCar(aiPositions[i].x, aiPositions[i].y, atan2(aiPositions[i].tangentY, aiPositions[i].tangentX), aiColors[i]);
    }

    // Overlay the five-light panel while keeping the starting grid visible.
    LCD.SetFontColor(BLACK);
    LCD.FillRectangle(94, 48, 132, 44);
    LCD.SetFontColor(WHITE);
    LCD.DrawRectangle(94, 48, 132, 44);
    LCD.SetFontScale(.5f);
    LCD.WriteAt("START", 143, 52);
    for (int i = 0; i < 5; i++) {
        int x = 112 + i * 24;
        LCD.SetFontColor(i < lightsOn ? RED : DARKGRAY);
        LCD.FillCircle(x, 76, 8);
        LCD.SetFontColor(WHITE);
        LCD.DrawCircle(x, 76, 8);
    }
    LCD.Update();
}

// Display the final sorted results and wait for the user to return to the menu.
void showRacerTimeTower(const RacerTrack &track, float playerTime, const float aiFinishTimes[3], int penalties) {
    const char *names[4] = {
        "PLAYER", "Furry Nick", "Furry Dr. Casale", "Furry Adarsh"
    };
    // Keep each name paired with its time while sorting the four competitors.
    float times[4] = {playerTime, aiFinishTimes[0], aiFinishTimes[1], aiFinishTimes[2]};

    // Sort finish times so the fastest racer appears first.
    for (int i = 0; i < 4; i++) {
        for (int j = i + 1; j < 4; j++) {
            if (times[j] < times[i]) {
                float swapTime = times[i];
                times[i] = times[j];
                times[j] = swapTime;
                const char *swapName = names[i];
                names[i] = names[j];
                names[j] = swapName;
            }
        }
    }

    // Clear first so no remnants from the final racing frame show behind results.
    LCD.Clear(BLACK);
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.75f);
    LCD.WriteAt("TIME TOWER", 98, 25);
    LCD.SetFontScale(.5f);
    LCD.WriteAt(track.name, 137, 45);

    for (int i = 0; i < 4; i++) {
        LCD.WriteAt(i + 1, 58, 72 + i * 25);
        LCD.WriteAt(names[i], 88, 72 + i * 25);
        LCD.WriteAt(times[i], 195, 72 + i * 25);
        LCD.WriteAt("s", 245, 72 + i * 25);
    }

    LCD.WriteAt("Penalties:", 95, 180);
    LCD.WriteAt(penalties, 155, 180);
    LCD.WriteAt("x 1s", 175, 180);
    DrawReturnButton();

    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y) && ReturnButtonTouched(x, y)) {
            while (LCD.Touch(&x, &y)) {}
            return;
        }
    }
}

// Set up a randomized three-lap race, simulate each frame, then show the results.
void racer() {
    const int samplesPerSegment = 8;
    const unsigned int aiColors[3] = {BLUE, YELLOW, CYAN};
    const RacerTrack tracks[] = {
        {"MONZA", monzaPoints, (int)(sizeof(monzaPoints) / sizeof(monzaPoints[0]))},
        {"MONACO", monacoPoints, (int)(sizeof(monacoPoints) / sizeof(monacoPoints[0]))},
        {"COTA", cotaPoints, (int)(sizeof(cotaPoints) / sizeof(cotaPoints[0]))}
    };

    // Choose one circuit for this race and build its sampled driving line.
    srand((unsigned int)TimeNowMSec());
    const RacerTrack &track = tracks[rand() % 3];
    ShowGameStartScreen(
        "RACER",
        130,
        "D-pad up/down speed; left/right steer.\n"
        "Drag to drive toward your finger.\n"
        "Three laps; avoid off-track penalties.",
        30);
    RacerPathPoint path[32 * samplesPerSegment];
    int pathCount;
    float lapLength;
    buildRacerPath(track, path, pathCount, lapLength);
    // Progress is measured in route distance, so three laps are three path lengths.
    float raceLength = 3.0f * lapLength;

    // Positive progress starts each AI ahead of the player on the staggered grid.
    float aiProgress[3] = {22.0f, 48.0f, 74.0f};
    float aiRaceLength[3];
    for (int i = 0; i < 3; i++) {
        aiRaceLength[i] = raceLength + aiProgress[i];
    }
    float aiLane[3] = {0.28f, 0.72f, 0.42f};
    RacerPosition startPosition = getRacerPosition(
        path, pathCount, lapLength, 0.0f, 0.5f);
    RacerPosition startAiPositions[3];
    for (int i = 0; i < 3; i++) {
        startAiPositions[i] = getRacerPosition(path, pathCount, lapLength, aiProgress[i], aiLane[i]);
    }
    // Keep the grid still until all five red lights have gone out.
    for (int lightsOn = 1; lightsOn <= 5; lightsOn++) {
        drawRacerStartLights(path, pathCount, track, startPosition, startAiPositions, aiColors, lightsOn);
        Sleep(500);
    }
    drawRacerStartLights(path, pathCount, track, startPosition, startAiPositions, aiColors, 0);
    Sleep(500);

    float playerX = startPosition.x;
    float playerY = startPosition.y;
    float playerHeading = atan2(startPosition.tangentY, startPosition.tangentX);
    float playerProgress = 0.0f;
    int playerLapCount = 0;
    float playerLapStartTime = 0.0f;
    float lastTrackDistance = 0.0f;
    float playerSpeed = 0.0f;
    float aiSpeed[3] = {4.0f, 4.1f, 3.9f};
    float aiFinishTimes[3] = {-1.0f, -1.0f, -1.0f};
    int aiMistakeFrames[3] = {0, 0, 0};
    int aiMistakeCooldown[3] = {180, 300, 420};
    float aiMistakeDirection[3] = {1.0f, -1.0f, 1.0f};
    // A negative finish time means that competitor has not crossed the finish yet.
    float playerFinishTime = -1.0f;
    float elapsedTime = 0.0f;
    int penaltyFrames = 0;
    int offTrackCount = 0;
    int penaltyCount = 0;
    bool wasOffTrack = false;
    bool allFinished = false;
    GameTouchGesture touchGesture;

    // Model each loop as 20 ms of race time; Sleep below paces the display loop.
    while (!allFinished) {
        const float frameTime = 0.02f;
        GameTouchState touch = ReadGameTouch();
        bool dragging = UpdateGameTouchGesture(touch, touchGesture);
        float dragSteering = 0.0f;
        bool dragAccelerate = false;
        bool dragReverse = false;
        if (dragging) {
            float targetX = touch.x - playerX;
            float targetY = touch.y - playerY;
            float targetDistance = sqrt(targetX * targetX + targetY * targetY);
            if (targetDistance > 12.0f) {
                const float pi = 3.14159265f;
                float targetHeading = atan2(targetY, targetX);
                float headingError = targetHeading - playerHeading;
                while (headingError > pi) {
                    headingError -= 2.0f * pi;
                }
                while (headingError < -pi) {
                    headingError += 2.0f * pi;
                }
                dragSteering = headingError / 0.55f;
            }
            if (dragSteering > 1.0f) {
                dragSteering = 1.0f;
            } else if (dragSteering < -1.0f) {
                dragSteering = -1.0f;
            }
            float dragBrakingDistance = 8.0f
                + 3.5f * playerSpeed * playerSpeed;
            dragAccelerate = targetDistance > dragBrakingDistance
                || playerSpeed < -0.08f;
            dragReverse = targetDistance <= dragBrakingDistance
                && playerSpeed > 0.08f;
        }
        elapsedTime += frameTime;
        // A penalty freezes player control for its remaining frames; the race clock
        // continues, so the penalty is reflected in the player's recorded time.
        bool servingPenalty = penaltyFrames > 0;
        if (servingPenalty) {
            penaltyFrames--;
        }

        RacerProjection playerProjection = projectRacerOntoTrack(path, pathCount, playerX, playerY, lastTrackDistance, lapLength);
        if (playerFinishTime < 0.0f && !servingPenalty) {
            // W accelerates, S reverses, and releasing both lets the car coast.
            // These fixed speed increments are applied once per simulation frame.
            bool accelerate = Keyboard.isPressed(KEY_W)
                || (!dragging && touch.up) || dragAccelerate;
            bool reverse = Keyboard.isPressed(KEY_S)
                || (!dragging && touch.down) || dragReverse;
            if (accelerate && !reverse) {
                playerSpeed += 0.08f;
            } else if (reverse && !accelerate) {
                playerSpeed -= 0.08f;
            } else {
                playerSpeed *= 0.995f;
            }
            // Clamp speed so movement and steering remain within the tuned range.
            if (playerSpeed > 4.8f) {
                playerSpeed = 4.8f;
            } else if (playerSpeed < -2.4f) {
                playerSpeed = -2.4f;
            }

            // Reduce steering authority when the car is too fast for the corner.
            // Straight-line safe speed is higher; a harder corner lowers the limit.
            float safeCornerSpeed = 4.3f - 1.9f * playerProjection.corner;
            float steering = 0.0f;
            if (Keyboard.isPressed(KEY_A) || (!dragging && touch.left)) {
                steering -= 1.0f;
            }
            if (Keyboard.isPressed(KEY_D) || (!dragging && touch.right)) {
                steering += 1.0f;
            }
            steering += dragSteering;
            if (steering > 1.0f) {
                steering = 1.0f;
            } else if (steering < -1.0f) {
                steering = -1.0f;
            }
            // Steering response grows with speed, but is scaled down above safe speed.
            float steeringResponse = 0.015f + fabs(playerSpeed) * 0.02f;
            if (fabs(playerSpeed) > safeCornerSpeed) {
                steeringResponse *= safeCornerSpeed / fabs(playerSpeed);
            }
            // Reverse steering direction while backing up so controls remain car-relative.
            float direction = playerSpeed < 0.0f ? -1.0f : 1.0f;
            playerHeading += steering * steeringResponse * direction;
            // Convert heading and scalar speed into horizontal/vertical screen motion.
            playerX += playerSpeed * cos(playerHeading) * 0.55f;
            playerY += playerSpeed * sin(playerHeading) * 0.55f;

            playerProjection = projectRacerOntoTrack(path, pathCount, playerX, playerY, lastTrackDistance, lapLength);
            // Clamp lateral movement at the barrier so the player cannot cut across the course.
            // The road extends to 13 units; this larger limit leaves a runoff
            // zone between the curb and the invisible wall collision boundary.
            const float wallLimit = 22.0f;
            if (fabs(playerProjection.lateral) > wallLimit) {
                float wallPosition = playerProjection.lateral < 0.0f
                    ? -wallLimit : wallLimit;
                RacerPosition trackPosition = getRacerPosition(
                    path, pathCount, lapLength, playerProjection.distance, 0.5f);
                float normalX = -trackPosition.tangentY;
                float normalY = trackPosition.tangentX;
                playerX = trackPosition.x + normalX * wallPosition;
                playerY = trackPosition.y + normalY * wallPosition;
                playerProjection = projectRacerOntoTrack(
                    path, pathCount, playerX, playerY,
                    lastTrackDistance, lapLength);
            }
            // Correct for the distance wrapping from the end of one lap to the start.
            float progressChange = playerProjection.distance - lastTrackDistance;
            if (progressChange < -lapLength / 2.0f) {
                progressChange += lapLength;
            } else if (progressChange > lapLength / 2.0f) {
                progressChange -= lapLength;
            }
            // Reject implausibly large projection jumps, which can occur near nearby
            // sections of track and otherwise grant free progress.
            float maxProgressChange = fabs(playerSpeed) * 1.1f + 2.0f;
            if (fabs(progressChange) <= maxProgressChange
                && fabs(playerProjection.lateral) <= 18.0f) {
                playerProgress += progressChange;
            }
            bool crossedFinishLine = progressChange > 0.0f
                && lastTrackDistance > lapLength * 0.75f
                && playerProjection.distance < lapLength * 0.25f;
            if (crossedFinishLine) {
                playerLapCount++;
                float lapTime = elapsedTime - playerLapStartTime;
                if (lapTime > 0.0f) {
                    RacerTotalLapTime += lapTime;
                    RacerCompletedLaps++;
                }
                playerLapStartTime = elapsedTime;
            }
            lastTrackDistance = playerProjection.distance;

            // Count a grass excursion only after the full car footprint is outside
            // the road; every third excursion serves a one-second penalty.
            bool offTrack = isRacerEntirelyOffTrack(path, pathCount, playerX, playerY, playerHeading, lastTrackDistance, lapLength);
            // Count a single excursion, not every frame spent outside the road.
            if (offTrack && !wasOffTrack) {
                offTrackCount++;
                if (offTrackCount >= 3) {
                    offTrackCount = 0;
                    penaltyCount++;
                    // 50 frames at 20 ms per frame equals a one-second control freeze.
                    penaltyFrames = 50;
                }
            }
            wasOffTrack = offTrack;

            // Leaving the road costs only a small amount of speed in addition to
            // the separate penalty system, rather than stopping the car outright.
            if (offTrack) {
                playerSpeed *= 0.997f;
            }

            if (playerLapCount >= 3
                && playerProjection.distance < lapLength * 0.25f) {
                playerProgress = raceLength;
                RacerPosition finishPosition = getRacerPosition(
                    path, pathCount, lapLength, 0.0f, 0.5f);
                float finishNormalX = -finishPosition.tangentY;
                float finishNormalY = finishPosition.tangentX;
                playerX = finishPosition.x
                    + finishNormalX * playerProjection.lateral;
                playerY = finishPosition.y
                    + finishNormalY * playerProjection.lateral;
                playerHeading = atan2(
                    finishPosition.tangentY, finishPosition.tangentX);
                playerFinishTime = elapsedTime;
            }
        }

        RacerPosition aiPositions[3];
        float aiFrameProgress[3];
        float aiFrameLane[3];
        for (int i = 0; i < 3; i++) {
            aiFrameProgress[i] = aiProgress[i];
            aiFrameLane[i] = aiLane[i];
        }
        for (int i = 0; i < 3; i++) {
            aiPositions[i] = getRacerPosition(path, pathCount, lapLength, aiProgress[i], aiLane[i]);
            // Occasional lane errors and braking make the AI imperfect.
            // Cooldown prevents mistake rolls from happening continuously.
            if (aiMistakeCooldown[i] > 0) {
                aiMistakeCooldown[i]--;
            } else if (rand() % 1000 < 4) {
                // A 4-in-1000 roll gives a low chance of a mistake each eligible frame.
                aiMistakeFrames[i] = 35;
                aiMistakeCooldown[i] = 250 + rand() % 250;
                aiMistakeDirection[i] = rand() % 2 == 0 ? -1.0f : 1.0f;
            }

            bool makingMistake = aiMistakeFrames[i] > 0;
            if (makingMistake) {
                aiMistakeFrames[i]--;
            }
            // AI speed and lane targets follow corner difficulty; mistakes perturb both.
            float targetSpeed = 4.7f - 1.1f * aiPositions[i].corner;
            if (makingMistake) {
                targetSpeed -= 0.8f;
            }

            // Gradually approach the target rather than changing speed instantly.
            if (aiFinishTimes[i] < 0.0f && aiSpeed[i] < targetSpeed) {
                aiSpeed[i] += 0.04f;
                if (aiSpeed[i] > targetSpeed) {
                    aiSpeed[i] = targetSpeed;
                }
            } else if (aiFinishTimes[i] < 0.0f && aiSpeed[i] > targetSpeed) {
                aiSpeed[i] -= 0.04f;
                if (aiSpeed[i] < targetSpeed) {
                    aiSpeed[i] = targetSpeed;
                }
            }

            // Use a wider, smoother line in corners; on straights the AI targets
            // a more central lane. A mistake temporarily offsets that target.
            float targetLane = 0.64f - 0.34f * aiPositions[i].corner;
            if (makingMistake) {
                targetLane += aiMistakeDirection[i] * 0.24f;
                if (targetLane < 0.1f) {
                    targetLane = 0.1f;
                } else if (targetLane > 0.9f) {
                    targetLane = 0.9f;
                }
            }

            bool avoidingCar = false;
            float closestCarGap = 32.0f;
            float avoidanceDirection = 0.0f;
            for (int other = 0; other < 3; other++) {
                if (other == i || aiFinishTimes[i] >= 0.0f
                    || aiFinishTimes[other] >= 0.0f) {
                    continue;
                }
                float gap = fmod(
                    aiFrameProgress[other] - aiFrameProgress[i], lapLength);
                if (gap > lapLength / 2.0f) {
                    gap -= lapLength;
                } else if (gap < -lapLength / 2.0f) {
                    gap += lapLength;
                }
                bool otherAhead = gap > 0.0f
                    || (fabs(gap) < 0.1f && i > other);
                float lateralGap = fabs(aiFrameLane[other] - aiFrameLane[i]) * 26.0f;
                if (otherAhead && gap < closestCarGap
                    && lateralGap < 14.0f) {
                    closestCarGap = gap;
                    if (aiFrameLane[i] < 0.5f
                        || (fabs(aiFrameLane[i] - 0.5f) < 0.05f && i % 2 == 0)) {
                        avoidanceDirection = 1.0f;
                    } else {
                        avoidanceDirection = -1.0f;
                    }
                    avoidingCar = true;
                }
            }
            if (avoidingCar) {
                targetLane += avoidanceDirection * 0.32f;
                if (targetLane < 0.1f) {
                    targetLane = 0.1f;
                } else if (targetLane > 0.9f) {
                    targetLane = 0.9f;
                }
                if (aiSpeed[i] > 0.8f) {
                    aiSpeed[i] -= 0.08f;
                }
            }

            // Small lane increments make the AI's line changes look smooth.
            float laneChangeSpeed = avoidingCar ? 0.035f : 0.01f;
            if (aiFinishTimes[i] < 0.0f && aiLane[i] < targetLane) {
                aiLane[i] += laneChangeSpeed;
            } else if (aiFinishTimes[i] < 0.0f && aiLane[i] > targetLane) {
                aiLane[i] -= laneChangeSpeed;
            }
            // Finished opponents stop advancing and retain their finish timestamp.
            if (aiFinishTimes[i] < 0.0f) {
                aiProgress[i] += aiSpeed[i] * 0.55f;
                if (aiProgress[i] >= aiRaceLength[i]) {
                    aiFinishTimes[i] = elapsedTime;
                    aiProgress[i] = 0.0f;
                }
            }
            aiPositions[i] = getRacerPosition(
                path, pathCount, lapLength, aiProgress[i], aiLane[i]);
        }

        float carX[4] = {playerX, aiPositions[0].x, aiPositions[1].x, aiPositions[2].x};
        float carY[4] = {playerY, aiPositions[0].y, aiPositions[1].y, aiPositions[2].y};
        bool carCollided[4] = {false, false, false, false};
        bool carActive[4] = {
            playerFinishTime < 0.0f,
            aiFinishTimes[0] < 0.0f,
            aiFinishTimes[1] < 0.0f,
            aiFinishTimes[2] < 0.0f
        };
        const float minimumCarGap = 12.0f;
        for (int pass = 0; pass < 2; pass++) {
            for (int first = 0; first < 4; first++) {
                for (int second = first + 1; second < 4; second++) {
                    if (!carActive[first] || !carActive[second]) {
                        continue;
                    }
                    float dx = carX[second] - carX[first];
                    float dy = carY[second] - carY[first];
                    float distance = sqrt(dx * dx + dy * dy);
                    if (distance >= minimumCarGap) {
                        continue;
                    }

                    float normalX = distance > 0.001f ? dx / distance : 1.0f;
                    float normalY = distance > 0.001f ? dy / distance : 0.0f;
                    float separation = (minimumCarGap - distance) * 0.5f;
                    carX[first] -= normalX * separation;
                    carY[first] -= normalY * separation;
                    carX[second] += normalX * separation;
                    carY[second] += normalY * separation;
                    carCollided[first] = true;
                    carCollided[second] = true;
                }
            }
        }

        playerX = carX[0];
        playerY = carY[0];
        if (carCollided[0]) {
            playerSpeed *= 0.65f;
            RacerProjection correctedPlayer = projectRacerOntoTrack(
                path, pathCount, playerX, playerY, lastTrackDistance, lapLength);
            float playerCorrection = correctedPlayer.distance - lastTrackDistance;
            if (playerCorrection < -lapLength / 2.0f) {
                playerCorrection += lapLength;
            } else if (playerCorrection > lapLength / 2.0f) {
                playerCorrection -= lapLength;
            }
            playerProgress += playerCorrection;
            lastTrackDistance = correctedPlayer.distance;
        }

        for (int i = 0; i < 3; i++) {
            aiPositions[i].x = carX[i + 1];
            aiPositions[i].y = carY[i + 1];
            if (carCollided[i + 1]) {
                aiSpeed[i] *= 0.65f;
                RacerProjection correctedAi = projectRacerOntoTrack(
                    path, pathCount, aiPositions[i].x, aiPositions[i].y,
                    aiProgress[i], lapLength);
                float wrappedAiProgress = fmod(aiProgress[i], lapLength);
                if (wrappedAiProgress < 0.0f) {
                    wrappedAiProgress += lapLength;
                }
                float aiCorrection = correctedAi.distance - wrappedAiProgress;
                if (aiCorrection < -lapLength / 2.0f) {
                    aiCorrection += lapLength;
                } else if (aiCorrection > lapLength / 2.0f) {
                    aiCorrection -= lapLength;
                }
                aiProgress[i] += aiCorrection;
                aiLane[i] = 0.5f - correctedAi.lateral / 26.0f;
                if (aiLane[i] < 0.0f) {
                    aiLane[i] = 0.0f;
                } else if (aiLane[i] > 1.0f) {
                    aiLane[i] = 1.0f;
                }
            }
        }

        // Draw the static track first, then cars and HUD elements over it.
        drawRacerTrack(path, pathCount, track);
        if (playerFinishTime < 0.0f) {
            drawRacerCar(playerX, playerY, playerHeading, RED);
        }
        for (int i = 0; i < 3; i++) {
            if (aiFinishTimes[i] < 0.0f) {
                drawRacerCar(aiPositions[i].x, aiPositions[i].y,
                             atan2(aiPositions[i].tangentY,
                                   aiPositions[i].tangentX), aiColors[i]);
            }
        }

        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(.5f);
        // Convert completed route distance into a human-facing lap number.
        int currentLap = (int)(playerProgress / lapLength) + 1;
        if (currentLap > 3) {
            currentLap = 3;
        } else if (currentLap < 1) {
            currentLap = 1;
        }
        LCD.WriteAt("LAP:", 72, 8);
        LCD.WriteAt(currentLap, 100, 8);
        LCD.WriteAt("/ 3", 110, 8);
        LCD.WriteAt("SPEED:", 145, 8);
        LCD.WriteAt((int)(playerSpeed * 20.0f), 185, 8);
        LCD.WriteAt("OFF:", 220, 8);
        LCD.WriteAt(offTrackCount, 248, 8);
        LCD.WriteAt("/3", 258, 8);
        LCD.WriteAt("D-PAD / DRAG TO DRIVE", 10, 22);
        LCD.WriteAt("PEN:", 215, 22);
        LCD.WriteAt(penaltyCount, 250, 22);
        if (penaltyFrames > 0) {
            LCD.SetFontColor(YELLOW);
            LCD.WriteAt("1s PENALTY", 190, 205);
        }
        DrawGameDPad(!dragging);
        // Present this frame, then wait roughly one frame interval before simulating again.
        LCD.Update();
        Sleep(20);

        // Keep the results screen hidden until every racer has finished.
        allFinished = playerFinishTime >= 0.0f;
        for (int i = 0; i < 3; i++) {
            if (aiFinishTimes[i] < 0.0f) {
                allFinished = false;
            }
        }
    }

    bool playerWonRace = true;
    for (int i = 0; i < 3; i++) {
        if (playerFinishTime >= aiFinishTimes[i]) {
            playerWonRace = false;
            break;
        }
    }
    if (playerWonRace) {
        RacerWins++;
    }

    showRacerTimeTower(track, playerFinishTime, aiFinishTimes, penaltyCount);
}

// Draw newline-separated text with a fixed vertical gap between each line.
void WriteLinesAt(const char *text, int x, int y) {
    std::string line;
    int lineNumber = 0;

    // Accumulate one line at a time because LCD.WriteAt receives a whole string.
    while (*text != '\0') {
        if (*text == '\n') {
            LCD.WriteAt(line, x, y + lineNumber * 16);
            line.clear();
            lineNumber++;
        } else {
            line += *text;
        }
        text++;
    }

    LCD.WriteAt(line, x, y + lineNumber * 16);
}

// Draw the shared circular menu button in the upper-left corner.
void DrawReturnButton() {
    LCD.SetFontColor(DIMGRAY);
    LCD.FillCircle(16, 16, 10);
    LCD.SetFontColor(GRAY);
    LCD.DrawCircle(16, 16, 10);
    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    LCD.WriteAt("M", 13, 12);
}

// Test touch distance from the button center against its clickable radius.
bool ReturnButtonTouched(float x, float y) {
    float dx = x - 16.0;
    float dy = y - 16.0;
    return dx * dx + dy * dy <= 14.0 * 14.0;
}

// Present the minigame list and dispatch a touch to the selected game.
void Start() {
    while (true) {

        LCD.Clear();

        // Pong
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 10, 220, 50);
        LCD.FillRectangle(50, 10, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Play Pong", 60, 35);

        // Runner
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 70, 220, 50);
        LCD.FillRectangle(50, 70, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Play Runner", 60, 95);

        // Platformer
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 130, 220, 50);
        LCD.FillRectangle(50, 130, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Play Platformer", 60, 155);

        // Racer
        // The racer is gated until all three prerequisite minigames are complete.
        if (PongWin == true && RunnerWin == true && PlatformerWin == true) {
            LCD.SetFontColor(WHITE);
            LCD.SetFontScale(1);
            LCD.DrawRectangle(50, 190, 220, 50);
            LCD.FillRectangle(50, 190, 220, 50);

            LCD.SetFontColor(BLACK);
            LCD.SetFontScale(.5);
            LCD.WriteAt("Play Racer", 60, 215);
        }

        DrawReturnButton();
        
        float x, y;
        // Convert the touch coordinate into a menu selection before calling a game.
        if (LCD.Touch(&x, &y)) {
            bool returnPressed = ReturnButtonTouched(x, y);
            int selection = 0;
            if (50.0 <= x && x <= 270.0 && 10.0 <= y && y <= 60.0) {
                selection = 1;
            } else if (50.0 <= x && x <= 270.0 && 70.0 <= y && y <= 120.0) {
                selection = 2;
            } else if (50.0 <= x && x <= 270.0 && 130.0 <= y && y <= 180.0) {
                selection = 3;
            } else if (50.0 <= x && x <= 270.0 && 190.0 <= y && y <= 240.0) {
                selection = 4;
            }

            // Wait for release so a held press does not immediately select again.
            while (LCD.Touch(&x, &y)) {}

            if (returnPressed) {
                return;
            } else if (selection == 1) {
                pong();
            } else if (selection == 2) {
                runner();
            } else if (selection == 3) {
                platformer();
            } else if (selection == 4 && PongWin == true && RunnerWin == true && PlatformerWin == true) {
                racer();
            }
        };

    }
}

// Show win totals accumulated during this run of the program.
void Stats() {
    LCD.Clear();

    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    LCD.WriteAt("WINS THIS SESSION", 100, 30);
    LCD.WriteAt("Pong:", 75, 65);
    LCD.WriteAt(PongWins, 210, 65);
    LCD.WriteAt("Runner:", 75, 95);
    LCD.WriteAt(RunnerWins, 210, 95);
    LCD.WriteAt("Platformer:", 75, 125);
    LCD.WriteAt(PlatformerWins, 210, 125);
    LCD.WriteAt("Racer:", 75, 155);
    LCD.WriteAt(RacerWins, 210, 155);
    LCD.WriteAt("Average lap (s):", 75, 185);
    if (RacerCompletedLaps > 0) {
        LCD.WriteAt((float)(RacerTotalLapTime / RacerCompletedLaps), 210, 185);
    } else {
        LCD.WriteAt("N/A", 210, 185);
    }

    DrawReturnButton();

    // Keep this informational screen open until the user taps the return button.
    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y)) {
            if (ReturnButtonTouched(x, y)) {
                while (LCD.Touch(&x, &y)) {}
                return;
            }
        }
    }
}

// Show the game's controls and rules, then return on a menu-button touch.
void Instructions() {
    LCD.Clear();

    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    WriteLinesAt("There are three minigames. Beat all three\n"
                 "to unlock the final game.\n"
                 "Pong: P1 W/S, d-pad, or drag. P2 arrows\n"
                 "or drag the right paddle. First to 10 wins.\n"
                 "Runner: A/D, d-pad, or drag to dodge.\n"
                 "Platformer: d-pad left/right move; up jumps.\n"
                 "Drag sideways to move; swipe up to jump.\n"
                 "Stomp the eagle from above; avoid spikes.\n"
                 "Clear one of three courses.\n"
                 "Racer: d-pad up/down accelerate/reverse;\n"
                 "left/right turn. Drag to drive toward\nyour finger.\n"
                 "Three off-track trips add a 1s penalty.\n"
                 "Tracks: Monza, Monaco, or COTA.",
                 15, 30);

    DrawReturnButton();

    // The same shared return-button hit test is used on each informational screen.
    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y)) {
            if (ReturnButtonTouched(x, y)) {
                while (LCD.Touch(&x, &y)) {}
                return;
            }
        }
    }
}

// Show the names credited for the project.
void Credits() {
    LCD.Clear();

    LCD.SetFontColor(WHITE);
    LCD.SetFontScale(.5);
    WriteLinesAt("Ben Eppolito\nDani Belkin\nThomas Sweeney", 60, 35);

    DrawReturnButton();

    // Wait here so the credits remain visible until the user chooses to leave.
    float x, y;
    while (true) {
        if (LCD.Touch(&x, &y)) {
            if (ReturnButtonTouched(x, y)) {
                while (LCD.Touch(&x, &y)) {}
                return;
            }
        }
    }
}

// Main navigation loop; each selection opens a screen and returns here afterward.
void Menu() {
    while (true) {
        LCD.Clear();

        // Start
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 10, 220, 50);
        LCD.FillRectangle(50, 10, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Touch to start", 60, 35);

        // Statistics
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 70, 220, 50);
        LCD.FillRectangle(50, 70, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("View Statistics", 60, 95);

        // Instructions
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 130, 220, 50);
        LCD.FillRectangle(50, 130, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Instructions", 60, 155);

        // Credits
        LCD.SetFontColor(WHITE);
        LCD.SetFontScale(1);
        LCD.DrawRectangle(50, 190, 220, 50);
        LCD.FillRectangle(50, 190, 220, 50);

        LCD.SetFontColor(BLACK);
        LCD.SetFontScale(.5);
        LCD.WriteAt("Credits", 60, 215);

        float x, y;
        // Translate touch coordinates to one of the four menu destinations.
        if (LCD.Touch(&x, &y)) {
            int selection = 0;
            if (50.0 <= x && x <= 270.0 && 10.0 <= y && y <= 60.0) {
                selection = 1;
            } else if (50.0 <= x && x <= 270.0 && 70.0 <= y && y <= 120.0) {
                selection = 2;
            } else if (50.0 <= x && x <= 270.0 && 130.0 <= y && y <= 180.0) {
                selection = 3;
            } else if (50.0 <= x && x <= 270.0 && 190.0 <= y && y <= 240.0) {
                selection = 4;
            }

            while (LCD.Touch(&x, &y)) {}

            if (selection == 1) {
                Start();
            } else if (selection == 2) {
                Stats();
            } else if (selection == 3) {
                Instructions();
            } else if (selection == 4) {
                Credits();
            }
        }
    }
}

// FEH simulator entry point: initialize the LCD, then remain in the menu loop.
int main() {
    // Clear background
    LCD.SetBackgroundColor(BLACK);
    LCD.Clear();

    Menu();
    while (1) {
        LCD.Update();
    }

    return 0;
}