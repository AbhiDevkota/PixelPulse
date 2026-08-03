#ifndef PACMAN_H
#define PACMAN_H

#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "pacman/ghost.h"
#include "pacman/map.h"
#include "files.h"
#include "common/highscore.h"

// Pac-Man game wala: letterboxed view, Escape = menu.
class Pacman {
public:
	explicit Pacman(sf::RenderWindow& window, corezone::FileManager& fileManager);

	bool initialize();
	void run();

private:
	enum class State { Playing, Won, Lost };
	enum class MenuPage { Main, Seeds, Settings };

	void setupView();                  // view wala: letterboxed logical area
	bool loadTextures();               // texture load wala
	bool loadAudio();                  // audio load wala
	void generateNewMap();             // seed wala: fresh maze
	void reset();                      // reset wala: fresh round (pellets + positions)
	void respawn();                    // death wala: respawn entities, pellets same

	void pollDirection();              // input wala: live key polling
	void update(float dt);             // game update wala
	void movePac(float dist);          // pacman movement wala (tunnel wrap samet)
	void collide();                    // ghost collision wala
	void render();                     // render wala
	void drawPac();                    // pacman draw wala
	void drawHud();                    // HUD draw wala (score/lives/level)

	// menu wala
	void processMenuEvents(bool& quit);
	void processGameEvents(bool& quit);
	void renderMenu();
	void renderMainMenu();
	void renderSeedsMenu();
	void renderSettingsMenu();
	void startNewGame();               // new game wala
	void startContinue();              // continue wala: same seed, score 0, 1 life
	void applySeed(uint32_t seed);     // custom seed wala
	void saveContinueData();           // save wala
	void loadContinueData();           // load wala
	void loadSoundSettings();
	void saveSoundSettings();
	void handleMenuJoystick();         // menu joystick wala
	void updateSoundVolumes();         // volume update wala
	void loadMenuTextures();
	void updateMenuAnimation(float dt);  // menu background animation wala
	void drawMenuBackground();
	void spawnFruit();                 // fruit wala: random empty tile ma spawn

	corezone::FileManager* fileManager_;
	corezone::GameDataManager gameData_;
	HighScore highScore_;

	sf::RenderWindow& window_;
	sf::View view_;

	Map map_;
	std::array<Ghost, 4> ghosts_;

	// Pac-Man entity (position in TILE units, fractional while moving)
	sf::Vector2f pacPos_{};
	Direction pacDir_ = Direction::NONE;
	Direction pacWant_ = Direction::NONE;
	bool pacWasCentered_ = false;   // edge-trigger: tile decisions per centre
	float pacAnimTimer_ = 0.f;
	int pacAnimFrame_ = 0;

	int score_ = 0;
	int lives_ = 3;
	int level_ = 1;
	State state_ = State::Playing;
	std::mt19937 rng_;
	uint32_t seed_ = 0;

	// Menu wala
	bool inMenu_ = true;
	MenuPage menuPage_ = MenuPage::Main;
	int menuIndex_ = 0;
	int seedsIndex_ = 0;
	int settingsIndex_ = 0;
	bool hasContinue_ = false;
	uint32_t continueSeed_ = 0;
	int continueScore_ = 0;
	int continueLives_ = 3;
	int continueLevel_ = 1;
	bool seedInputActive_ = false;
	bool customSeedSet_ = false;
	std::string seedInputStr_;
	float masterVol_ = 90.f;
	float effectVol_ = 65.f;
	sf::Clock menuJoyClock_;

	// Menu background animation wala
	int menuAnimFrame_ = 0;
	float menuAnimTimer_ = 0.f;
	float menuDirTimer_ = 2.f;
	sf::Vector2f menuPacPos_{ -100.f, 200.f };
	sf::Vector2f menuGhostPos_{ -20.f, 200.f };
	int menuAnimDir_ = 0;
	sf::Texture menuGhostTex_;

	bool hasFont_ = false;
	sf::Font font_;
	std::array<std::array<sf::Texture, 2>, 4> playerTex_;   // [dir][frame]
	sf::Texture playerNeutral_;

	// Fruit wala
	sf::Vector2f fruitPos_{ -1.f, -1.f };
	std::array<sf::Texture, 6> fruitTex_;
	int fruitIndex_ = 0;
	bool fruitActive_ = false;
	int pelletsEaten_ = 0;

	// Sound wala
	sf::Music bgMusic_;
	sf::SoundBuffer foodBuf_, powerBuf_, ghostBuf_, hurtBuf_, gameOverBuf_;
	std::unique_ptr<sf::Sound> foodSnd_, powerSnd_, ghostSnd_, hurtSnd_, gameOverSnd_;
	sf::SoundBuffer fruitBuf_;
	std::unique_ptr<sf::Sound> fruitSnd_;
};

void runPacMan(sf::RenderWindow& window, corezone::FileManager& fileManager);

#endif
