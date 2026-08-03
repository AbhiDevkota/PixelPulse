#include "pacman/pacman.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
	constexpr float kSpeed = 5.0f;      // tiles per second wala
	constexpr float kAnimRate = 0.15f;  // animation frame interval

	// Ghost sprite folders, ghost order wala (blinky, inky, pinky, clyde)
	const std::array<std::string, 4> kGhostNames = { "blinky", "inky", "pinky", "clyde" };

	bool centered(const sf::Vector2f& p) {
		return std::abs(p.x - std::round(p.x)) < 0.05f &&
			std::abs(p.y - std::round(p.y)) < 0.05f;
	}
}

void runPacMan(sf::RenderWindow& window, corezone::FileManager& fileManager) {
	Pacman game(window, fileManager);
	if (game.initialize()) {
		game.run();
	}
}

Pacman::Pacman(sf::RenderWindow& window, corezone::FileManager& fileManager)
	: fileManager_(&fileManager), gameData_(fileManager, "PACMAN"), highScore_(gameData_), window_(window), rng_(std::random_device{}()) {
}

bool Pacman::initialize() {
	setupView();
	// framerate cap wala: nahaleko bhaye FPS runaway huncha ra tile-center
	// movement snap garna garho huncha; event queue pani responsive rahanxa.
	window_.setFramerateLimit(60);
	map_.loadTextures();
	loadTextures();

	for (int i = 0; i < 4; ++i) {
		ghosts_[i].init(i, kGhostNames[i]);
		ghosts_[i].loadTextures();
	}

	hasFont_ = font_.openFromFile("fonts/regular.ttf");
	if (!hasFont_) std::cerr << "Warning: failed to load font fonts/regular.ttf\n";

	generateNewMap();
	reset();
	loadAudio();
	loadMenuTextures();
	return true;
}

// view wala: logical area (COLS*TILE + HUD) lai screen ko ~60% ma letterbox garxa
void Pacman::setupView() {
	const sf::Vector2f logical{ Map::COLS * Map::TILE, Map::ROWS * Map::TILE + Map::HUD };
	const sf::Vector2f screen{ float(window_.getSize().x), float(window_.getSize().y) };
	const float coverage = 0.60f;
	const float scale = std::min(coverage * screen.x / logical.x,
		coverage * screen.y / logical.y);
	const float vpW = (logical.x * scale) / screen.x;
	const float vpH = (logical.y * scale) / screen.y;
	view_ = sf::View(sf::FloatRect({ 0.f, 0.f }, logical));
	view_.setViewport(sf::FloatRect({ (1.f - vpW) * 0.5f, (1.f - vpH) * 0.5f }, { vpW, vpH }));
	window_.setView(view_);
}

bool Pacman::loadTextures() {
	if (!playerNeutral_.loadFromFile("assets/pacman/player1/neutral.png"))
		std::cerr << "Warning: failed to load assets/pacman/player1/neutral.png\n";

	const char* dirs[4] = { "up", "down", "left", "right" };
	for (int d = 0; d < 4; ++d) {
		for (int f = 0; f < 2; ++f) {
			std::string path = std::string("assets/pacman/player1/") + dirs[d] + "_" + std::to_string(f + 1) + ".png";
			if (!playerTex_[d][f].loadFromFile(path))
				std::cerr << "Warning: failed to load " << path << "\n";
		}
	}
	const char* fruitFiles[6] = { "apple", "cherry", "lime", "peach", "pineapple", "strawberry" };
	for (int i = 0; i < 6; ++i) {
		std::string path = std::string("assets/pacman/edibles/") + fruitFiles[i] + ".png";
		if (!fruitTex_[i].loadFromFile(path))
			std::cerr << "Warning: failed to load " << path << "\n";
	}
	return true;
}

bool Pacman::loadAudio() {
	auto loadSnd = [&](sf::SoundBuffer& buf, std::unique_ptr<sf::Sound>& snd, const std::string& path, float vol) {
		if (!buf.loadFromFile(path)) {
			std::cerr << "Warning: failed to load audio: " << path << "\n";
			return;
		}
		snd = std::make_unique<sf::Sound>(buf);
		snd->setVolume(vol);
		};
	if (!bgMusic_.openFromFile("audios/pacman/background_music.wav"))
		std::cerr << "Warning: failed to load audios/pacman/background_music.wav\n";
	else {
		bgMusic_.setLooping(true);
		bgMusic_.setVolume(90.f);
	}
	loadSnd(foodBuf_, foodSnd_, "audios/pacman/food_chomp.wav", 50.f);
	loadSnd(powerBuf_, powerSnd_, "audios/pacman/power_pellet_chomp.wav", 65.f);
	loadSnd(ghostBuf_, ghostSnd_, "audios/pacman/ghost_chomp.wav", 65.f);
	loadSnd(hurtBuf_, hurtSnd_, "audios/pacman/hurt.wav", 65.f);
	loadSnd(gameOverBuf_, gameOverSnd_, "audios/pacman/game_over.wav", 65.f);
	loadSnd(fruitBuf_, fruitSnd_, corezone::AssetPath::getAudioPath("snake/food_crunch.wav"), 65.f);
	return true;
}

// seed wala: random seed bata fresh maze
void Pacman::generateNewMap() {
	seed_ = rng_();
	map_.loadGenerated(seed_);   // yo le internally initial reset pani garxa
}

void Pacman::reset() {
	map_.reset();
	pacPos_ = map_.pacSpawn();
	pacDir_ = pacWant_ = Direction::NONE;
	pacWasCentered_ = false;
	pacAnimTimer_ = 0.f;
	pacAnimFrame_ = 0;

	fruitActive_ = false;
	fruitPos_ = { -1.f, -1.f };
	pelletsEaten_ = 0;

	const auto& spawns = map_.ghostSpawns();
	for (int i = 0; i < 4; ++i)
		ghosts_[i].reset(spawns[i], map_.ghostHome());
}

void Pacman::respawn() {
	// death wala: entities reposition, tara pellets khako nai rahanxa
	pacPos_ = map_.pacSpawn();
	pacDir_ = pacWant_ = Direction::NONE;
	pacWasCentered_ = false;
	pacAnimTimer_ = 0.f;
	pacAnimFrame_ = 0;

	const auto& spawns = map_.ghostSpawns();
	for (int i = 0; i < 4; ++i)
		ghosts_[i].reset(spawns[i], map_.ghostHome());
}

void Pacman::run() {
	sf::Clock clock;
	bool quit = false;
	loadContinueData();
	loadSoundSettings();
	inMenu_ = true;
	menuPage_ = MenuPage::Main;
	menuIndex_ = 0;

	// main loop wala: menu/game mode switch, dt clamp
	while (window_.isOpen() && !quit) {
		float dt = clock.restart().asSeconds();
		dt = std::min(dt, 0.05f);

		if (inMenu_) {
			processMenuEvents(quit);
			updateMenuAnimation(dt);
			renderMenu();
		}
		else {
			processGameEvents(quit);
			if (state_ == State::Playing) {
				pollDirection();
				update(dt);
			}
			if (!inMenu_) {
				render();
			}
		}
	}
	// game bata quit gareko bhaye state save wala
	if (!inMenu_) saveContinueData();
	bgMusic_.stop();
	saveSoundSettings();
	if (window_.isOpen()) window_.setView(window_.getDefaultView());
}

void Pacman::processGameEvents(bool&) {
	while (const std::optional event = window_.pollEvent()) {
		if (event->is<sf::Event::Closed>()) {
			window_.close();
			return;
		}
		if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
			using K = sf::Keyboard::Key;
			switch (key->code) {
			case K::Escape:
				saveContinueData();
				bgMusic_.stop();
				inMenu_ = true;
				menuPage_ = MenuPage::Main;
				menuIndex_ = 0;
				return;
			case K::R:
				generateNewMap();
				score_ = 0; lives_ = 3;
				state_ = State::Playing;
				reset();
				break;
			case K::Enter:
				if (state_ == State::Lost) {
					generateNewMap();
					score_ = 0; lives_ = 3;
					level_ = 1;
					state_ = State::Playing;
					reset();
				}
				break;
			default: break;
			}
		}
		if (const auto* jb = event->getIf<sf::Event::JoystickButtonPressed>()) {
			if (jb->button == 1) {
				saveContinueData();
				bgMusic_.stop();
				inMenu_ = true;
				menuPage_ = MenuPage::Main;
				menuIndex_ = 0;
				return;
			}
			if (state_ == State::Lost) {
				generateNewMap();
				score_ = 0; lives_ = 3;
				level_ = 1;
				state_ = State::Playing;
				reset();
			}
		}
	}
}

// input wala: keyboard + joystick live polling. sf::Event::KeyPressed ma
// bharsa gareko bhaye event queue starve huda pacman freeze huncha; hardware
// key state direct poll garepachi tyo problem chaina. Held key = direction
// latch (buffered-turn wala), movePac() le tile khulda matra commit garxa.
void Pacman::pollDirection() {
	using K = sf::Keyboard::Key;
	// tunnel wala: map bata bahira hudai input ignore garxa, pheri emerge
	// nahunjel usko direction fix rahanxa
	if (pacPos_.x < 0.f || pacPos_.x >= float(Map::COLS)) return;
	if (sf::Keyboard::isKeyPressed(K::Up) || sf::Keyboard::isKeyPressed(K::W))
		pacWant_ = Direction::UP;
	else if (sf::Keyboard::isKeyPressed(K::Down) || sf::Keyboard::isKeyPressed(K::S))
		pacWant_ = Direction::DOWN;
	else if (sf::Keyboard::isKeyPressed(K::Left) || sf::Keyboard::isKeyPressed(K::A))
		pacWant_ = Direction::LEFT;
	else if (sf::Keyboard::isKeyPressed(K::Right) || sf::Keyboard::isKeyPressed(K::D))
		pacWant_ = Direction::RIGHT;

	if (!sf::Joystick::isConnected(0)) return;
	const float t = 50.f;
	const float x = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::X);
	const float y = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::Y);
	const float px = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::PovX);
	const float py = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::PovY);
	const bool up = y < -t || py > t;
	const bool down = y > t || py < -t;
	const bool left = x < -t || px < -t;
	const bool right = x > t || px > t;
	if (up) pacWant_ = Direction::UP;
	else if (down) pacWant_ = Direction::DOWN;
	else if (left) pacWant_ = Direction::LEFT;
	else if (right) pacWant_ = Direction::RIGHT;
}

void Pacman::update(float dt) {
	const float dist = kSpeed * dt;

	// animation wala: moving chhau bhane frame toggle
	if (pacDir_ != Direction::NONE) {
		pacAnimTimer_ += dt;
		if (pacAnimTimer_ >= kAnimRate) {
			pacAnimTimer_ -= kAnimRate;
			pacAnimFrame_ = 1 - pacAnimFrame_;
		}
	}

	movePac(dist);
	// ghost position wala: euta ghost move huda arko lai updated position
	// dekhaune taaki collision avoidance correct rahos
	std::array<sf::Vector2f, 4> gpos;
	for (int i = 0; i < 4; ++i) gpos[i] = ghosts_[i].pos();
	for (int i = 0; i < 4; ++i) {
		ghosts_[i].update(dt, dist, pacPos_, map_, gpos, rng_);
		gpos[i] = ghosts_[i].pos();
	}
	collide();

	// fruit wala: 10 pellets khayepachi fruit spawn
	if (!fruitActive_ && pelletsEaten_ > 0 && pelletsEaten_ % 10 == 0)
		spawnFruit();

	// level wala: sabai pellet sakiyo bhane next level
	if (map_.pelletsRemaining() == 0) {
		level_++;
		seed_ = rng_();
		map_.loadGenerated(seed_);
		reset();
	}
}

void Pacman::movePac(float dist) {
	// tile-center wala: turn/eat decision tile center ma aayepachi matra garxa
	// (wall ma adkera naya turn kurdai baseko bhaye pani) — hare frame re-snap
	// garne bhayeko bhaye step tolerance bhandai sano huda pacman pin huncha
	const bool atCenter = centered(pacPos_);
	if (atCenter && (!pacWasCentered_ || pacDir_ == Direction::NONE)) {
		pacPos_ = { std::round(pacPos_.x), std::round(pacPos_.y) };
		int c = int(pacPos_.x), r = int(pacPos_.y);

		// tunnel wala: map bata bahira sabai column open jasto dekhinxa, so
		// direction input ignore garinxa pheri emerge nahunjel
		const bool inTunnel = (c < 0 || c >= Map::COLS);
		if (!inTunnel) {
			if (pacWant_ != Direction::NONE) {
				sf::Vector2i wd = dirDelta(pacWant_);
				if (!map_.isWall(c + wd.x, r + wd.y)) pacDir_ = pacWant_;
			}
			sf::Vector2i cd = dirDelta(pacDir_);
			if (map_.isWall(c + cd.x, r + cd.y)) pacDir_ = Direction::NONE;
		}

		// pellet khane wala: dot = 10, power = 50 + ghosts frightened
		Map::Eat eaten = map_.consume(c, r);
		if (eaten == Map::Eat::Dot) {
			score_ += 10;
			pelletsEaten_++;
			if (foodSnd_) foodSnd_->play();
		}
		else if (eaten == Map::Eat::Power) {
			score_ += 50;
			pelletsEaten_++;
			if (powerSnd_) powerSnd_->play();
			for (auto& g : ghosts_) g.setFrightened(7.f);
		}

		// fruit wala: fruit khayo = +20 + ghosts frightened
		if (fruitActive_ && int(fruitPos_.x) == c && int(fruitPos_.y) == r) {
			score_ += 20;
			fruitActive_ = false;
			fruitPos_ = { -1.f, -1.f };
			if (fruitSnd_) fruitSnd_->play();
			for (auto& g : ghosts_)
				g.setFrightened(4.f);
		}
	}
	pacWasCentered_ = atCenter;

	// movement wala: direction anusar move + tunnel wrap
	if (pacDir_ != Direction::NONE) {
		sf::Vector2i d = dirDelta(pacDir_);
		pacPos_.x += d.x * dist;
		pacPos_.y += d.y * dist;
		if (pacPos_.x < -1.f)             pacPos_.x = Map::COLS;   // tunnel wrap wala
		else if (pacPos_.x > Map::COLS)   pacPos_.x = -1.f;
	}
}

// collision wala: ghost sanga bhidyo bhane — frightened = ghost khau, else life ghatxa
void Pacman::collide() {
	for (auto& g : ghosts_) {
		if (g.isDead() || g.isReviving()) continue;

		float dx = g.pos().x - pacPos_.x;
		float dy = g.pos().y - pacPos_.y;
		if (dx * dx + dy * dy < 0.25f) {
			if (g.isFrightened()) {
				score_ += 200;
				if (ghostSnd_) ghostSnd_->play();
				g.eat();
			}
			else {
				if (--lives_ <= 0) {
					state_ = State::Lost;
					highScore_.set(score_);
					if (gameOverSnd_) gameOverSnd_->play();
				}
				else {
					if (hurtSnd_) hurtSnd_->play();
					respawn();
				}
				return;
			}
		}
	}
}

// render wala: map + fruit + pacman + ghosts + HUD
void Pacman::render() {
	window_.setView(view_);
	window_.clear(sf::Color::Black);
	map_.render(window_);
	if (fruitActive_ && fruitTex_[fruitIndex_].getSize().x > 0) {
		sf::Sprite fruit(fruitTex_[fruitIndex_]);
		fruit.setPosition(Map::toPixel(fruitPos_));
		window_.draw(fruit);
	}
	drawPac();
	for (auto& g : ghosts_) g.render(window_);
	drawHud();
	window_.display();
}

// pacman draw wala: direction + anim frame anusar texture
void Pacman::drawPac() {
	const sf::Texture* tex = &playerNeutral_;
	if (pacDir_ != Direction::NONE) tex = &playerTex_[dirIndex(pacDir_)][pacAnimFrame_];
	if (tex->getSize().x == 0) return;

	sf::Sprite sprite(*tex);
	sprite.setPosition(Map::toPixel(pacPos_));
	window_.draw(sprite);
}

void Pacman::drawHud() {
	window_.setView(window_.getDefaultView());
	const sf::Vector2f ws{ float(window_.getSize().x), float(window_.getSize().y) };
	const float margin = ws.x * 0.03f;
	const unsigned fontSize = std::clamp(unsigned(ws.y / 28.f), 20u, 36u);

	// HUD wala: score / best / level / lives / banner
	if (hasFont_) {
		sf::Text t(font_, "SCORE  " + std::to_string(score_), fontSize);
		t.setFillColor(sf::Color(255, 255, 100));
		t.setPosition({ margin, margin * 0.4f });
		window_.draw(t);
	}

	// best score, score ko tala
	if (hasFont_) {
		sf::Text hs(font_, "BEST  " + std::to_string(highScore_.get()), unsigned(fontSize * 0.8f));
		hs.setFillColor(sf::Color(180, 180, 180));
		hs.setPosition({ margin, margin * 0.4f + fontSize * 1.1f });
		window_.draw(hs);
	}

	// level, top-center
	if (hasFont_) {
		sf::Text lvl(font_, "LEVEL " + std::to_string(level_), fontSize);
		lvl.setFillColor(sf::Color(100, 200, 255));
		auto lb = lvl.getLocalBounds();
		lvl.setOrigin(lb.position + sf::Vector2f(lb.size.x / 2.f, 0.f));
		lvl.setPosition({ ws.x / 2.f, margin * 0.4f });
		window_.draw(lvl);
	}

	// lives, top-right: sano neutral pacman icons
	const float iconSize = fontSize * 1.0f;
	const float gap = iconSize * 0.3f;
	if (playerNeutral_.getSize().x > 0 && lives_ > 0) {
		const float scale = iconSize / float(playerNeutral_.getSize().x);
		sf::Sprite icon(playerNeutral_);
		icon.setScale({ scale, scale });
		for (int i = 0; i < lives_; ++i) {
			icon.setPosition({ ws.x - margin - (lives_ - i) * (iconSize + gap) + gap, margin * 0.4f });
			window_.draw(icon);
		}
	}

	// win/lose banner wala, center
	if (state_ != State::Playing && hasFont_) {
		auto centre = [&](sf::Text& txt, float y) {
			const sf::FloatRect b = txt.getLocalBounds();
			txt.setOrigin(b.position + b.size / 2.f);
			txt.setPosition({ ws.x / 2.f, y });
			window_.draw(txt);
		};

		sf::Text title(font_, state_ == State::Won ? "YOU WIN" : "GAME OVER",
			std::clamp(unsigned(ws.y / 22.f), 28u, 52u));
		title.setFillColor(state_ == State::Won ? sf::Color::Green : sf::Color::Red);
		centre(title, ws.y / 2.f - fontSize);

		sf::Text hint(font_, "PRESS ENTER", fontSize);
		hint.setFillColor(sf::Color::White);
		centre(hint, ws.y / 2.f + fontSize * 1.6f);
	}
}

// ===========================================================================
// menu event handling wala
// ===========================================================================
void Pacman::handleMenuJoystick() {
	if (!sf::Joystick::isConnected(0)) return;
	if (seedInputActive_) return;

	float delay = menuJoyClock_.getElapsedTime().asSeconds();
	if (delay < 0.15f) return;

	float yAxis = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::Y);
	float dpadY = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::PovY);
	float xAxis = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::X);
	float dpadX = sf::Joystick::getAxisPosition(0, sf::Joystick::Axis::PovX);

	bool moved = false;

	if (menuPage_ == MenuPage::Main) {
		const int n = 5;
		if (yAxis < -50.f || dpadY > 50.f) {
			menuIndex_ = (menuIndex_ - 1 + n) % n; moved = true;
		}
		else if (yAxis > 50.f || dpadY < -50.f) {
			menuIndex_ = (menuIndex_ + 1) % n; moved = true;
		}
	}
	else if (menuPage_ == MenuPage::Seeds) {
		const int n = 3;
		if (!seedInputActive_) {
			if (yAxis < -50.f || dpadY > 50.f) {
				seedsIndex_ = (seedsIndex_ - 1 + n) % n; moved = true;
			}
			else if (yAxis > 50.f || dpadY < -50.f) {
				seedsIndex_ = (seedsIndex_ + 1) % n; moved = true;
			}
		}
	}
	else if (menuPage_ == MenuPage::Settings) {
		const int n = 3;
		if (yAxis < -50.f || dpadY > 50.f) {
			settingsIndex_ = (settingsIndex_ - 1 + n) % n; moved = true;
		}
		else if (yAxis > 50.f || dpadY < -50.f) {
			settingsIndex_ = (settingsIndex_ + 1) % n; moved = true;
		}
		else if (xAxis < -50.f || dpadX < -50.f) {
			if (settingsIndex_ == 0) { masterVol_ = std::max(0.f, masterVol_ - 3.f); bgMusic_.setVolume(masterVol_); moved = true; }
			else if (settingsIndex_ == 1) { effectVol_ = std::max(0.f, effectVol_ - 3.f); updateSoundVolumes(); moved = true; }
		}
		else if (xAxis > 50.f || dpadX > 50.f) {
			if (settingsIndex_ == 0) { masterVol_ = std::min(100.f, masterVol_ + 3.f); bgMusic_.setVolume(masterVol_); moved = true; }
			else if (settingsIndex_ == 1) { effectVol_ = std::min(100.f, effectVol_ + 3.f); updateSoundVolumes(); moved = true; }
		}
	}

	if (moved) menuJoyClock_.restart();
}

// menu events wala: keyboard + joystick navigate, seed input pani
void Pacman::processMenuEvents(bool& quit) {
	while (const std::optional event = window_.pollEvent()) {
		if (event->is<sf::Event::Closed>()) {
			window_.close();
			return;
		}

		if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
			using K = sf::Keyboard::Key;

			if (key->code == K::Escape) {
				if (seedInputActive_) {
					seedInputActive_ = false;
					seedInputStr_.clear();
				}
				else if (menuPage_ == MenuPage::Main) {
					quit = true;
				}
				else {
					menuPage_ = MenuPage::Main;
					menuIndex_ = 0;
				}
				return;
			}

			if (menuPage_ == MenuPage::Main) {
				const int n = 5;
				if (key->code == K::Up || key->code == K::W) {
					menuIndex_ = (menuIndex_ - 1 + n) % n;
				}
				else if (key->code == K::Down || key->code == K::S) {
					menuIndex_ = (menuIndex_ + 1) % n;
				}
				else if (key->code == K::Enter || key->code == K::Space) {
					switch (menuIndex_) {
					case 0: startNewGame(); return;
					case 1: if (hasContinue_) { startContinue(); } return;
					case 2: menuPage_ = MenuPage::Seeds; seedsIndex_ = 0; seedInputStr_.clear(); seedInputActive_ = false; return;
					case 3: menuPage_ = MenuPage::Settings; settingsIndex_ = 0; return;
					case 4: quit = true; return;
					}
				}
			}
			else if (menuPage_ == MenuPage::Seeds) {
				if (seedInputActive_) {
					if (key->code == K::Enter) {
						if (!seedInputStr_.empty()) {
							char* end = nullptr;
							unsigned long val = std::strtoul(seedInputStr_.c_str(), &end, 10);
							if (end != seedInputStr_.c_str()) {
								applySeed(static_cast<uint32_t>(val));
							}
						}
						seedInputActive_ = false;
					}
					return;
				}
				const int n = 3;
				if (key->code == K::Up || key->code == K::W) {
					seedsIndex_ = (seedsIndex_ - 1 + n) % n;
				}
				else if (key->code == K::Down || key->code == K::S) {
					seedsIndex_ = (seedsIndex_ + 1) % n;
				}
				else if (key->code == K::Enter || key->code == K::Space) {
					if (seedsIndex_ == 0) {
						seedInputStr_ = std::to_string(seed_);
						seedInputActive_ = true;
					}
					else if (seedsIndex_ == 1) {
						seedInputActive_ = true;
						seedInputStr_.clear();
					}
					else if (seedsIndex_ == 2) {
						menuPage_ = MenuPage::Main;
						menuIndex_ = 0;
					}
				}
			}
			else if (menuPage_ == MenuPage::Settings) {
				const int n = 3;
				if (key->code == K::Up || key->code == K::W) {
					settingsIndex_ = (settingsIndex_ - 1 + n) % n;
				}
				else if (key->code == K::Down || key->code == K::S) {
					settingsIndex_ = (settingsIndex_ + 1) % n;
				}
				else if (key->code == K::Enter || key->code == K::Space) {
					if (settingsIndex_ == 2) {
						menuPage_ = MenuPage::Main;
						menuIndex_ = 0;
					}
				}
				else if (key->code == K::Left || key->code == K::A) {
					if (settingsIndex_ == 0) {
						masterVol_ = std::max(0.f, masterVol_ - 5.f);
						bgMusic_.setVolume(masterVol_);
					}
					else if (settingsIndex_ == 1) {
						effectVol_ = std::max(0.f, effectVol_ - 5.f);
						updateSoundVolumes();
					}
				}
				else if (key->code == K::Right || key->code == K::D) {
					if (settingsIndex_ == 0) {
						masterVol_ = std::min(100.f, masterVol_ + 5.f);
						bgMusic_.setVolume(masterVol_);
					}
					else if (settingsIndex_ == 1) {
						effectVol_ = std::min(100.f, effectVol_ + 5.f);
						updateSoundVolumes();
					}
				}
			}
		}

		if (seedInputActive_ && menuPage_ == MenuPage::Seeds) {
			if (const auto* text = event->getIf<sf::Event::TextEntered>()) {
				if (text->unicode >= 32 && text->unicode < 127) {
					if (seedInputStr_.size() < 20) {
						seedInputStr_ += static_cast<char>(text->unicode);
					}
				}
				else if (text->unicode == 8 && !seedInputStr_.empty()) {
					seedInputStr_.pop_back();
				}
			}
		}

		if (const auto* jb = event->getIf<sf::Event::JoystickButtonPressed>()) {
			if (seedInputActive_) {
				if (jb->button == 1) { seedInputActive_ = false; }
				return;
			}
			if (menuPage_ == MenuPage::Main) {
				if (jb->button == 0) {
					switch (menuIndex_) {
					case 0: startNewGame(); return;
					case 1: if (hasContinue_) { startContinue(); } return;
					case 2: menuPage_ = MenuPage::Seeds; seedsIndex_ = 0; seedInputStr_.clear(); seedInputActive_ = false; return;
					case 3: menuPage_ = MenuPage::Settings; settingsIndex_ = 0; return;
					case 4: quit = true; return;
					}
				}
				if (jb->button == 1) { quit = true; return; }
			}
			else if (menuPage_ == MenuPage::Seeds) {
				if (jb->button == 0) {
					if (seedsIndex_ == 0) { seedInputStr_ = std::to_string(seed_); seedInputActive_ = true; }
					else if (seedsIndex_ == 1) { seedInputActive_ = true; seedInputStr_.clear(); }
					else if (seedsIndex_ == 2) { menuPage_ = MenuPage::Main; menuIndex_ = 0; }
				}
				if (jb->button == 1) { menuPage_ = MenuPage::Main; menuIndex_ = 0; }
			}
			else if (menuPage_ == MenuPage::Settings) {
				if (jb->button == 0 && settingsIndex_ == 2) { menuPage_ = MenuPage::Main; menuIndex_ = 0; }
				if (jb->button == 1) { menuPage_ = MenuPage::Main; menuIndex_ = 0; }
			}
		}
	}

	handleMenuJoystick();
}

// ===========================================================================
// menu rendering wala
// ===========================================================================
void Pacman::renderMenu() {
	window_.setView(window_.getDefaultView());
	window_.clear(sf::Color::Black);

	drawMenuBackground();

	switch (menuPage_) {
	case MenuPage::Main:  renderMainMenu(); break;
	case MenuPage::Seeds: renderSeedsMenu(); break;
	case MenuPage::Settings: renderSettingsMenu(); break;
	}

	window_.display();
}

// main menu render wala: items + selected highlight
void Pacman::renderMainMenu() {
	auto ws = window_.getSize();
	float cx = ws.x / 2.f;

	if (hasFont_) {
		sf::Text title(font_, "PAC-MAN", std::clamp(unsigned(ws.y / 14.f), 40u, 72u));
		title.setStyle(sf::Text::Bold);
		title.setFillColor(sf::Color(255, 255, 0));
		auto tb = title.getLocalBounds();
		title.setOrigin(tb.position + sf::Vector2f(tb.size.x / 2.f, 0.f));
		title.setPosition({ cx, ws.y * 0.10f });
		window_.draw(title);
	}

	const std::vector<std::string> items = { "NEW GAME", "CONTINUE", "SEEDS", "SETTINGS", "EXIT" };
	const float itemW = 300.f;
	const float itemH = 50.f;
	const float gap = 16.f;
	const int n = static_cast<int>(items.size());
	float blockH = n * itemH + (n - 1) * gap;
	float startY = (ws.y - blockH) / 2.f + 20.f;

	for (int i = 0; i < n; ++i) {
		bool sel = (i == menuIndex_);
		bool disabled = (i == 1 && !hasContinue_);

		sf::RectangleShape bg({ itemW, itemH });
		bg.setPosition({ cx - itemW / 2.f, startY + i * (itemH + gap) });
		if (sel) {
			bg.setFillColor(sf::Color(60, 60, 70));
			bg.setOutlineColor(sf::Color(255, 255, 255));
			bg.setOutlineThickness(2.f);
		}
		else {
			bg.setFillColor(sf::Color(30, 30, 35));
			bg.setOutlineColor(sf::Color(80, 80, 80));
			bg.setOutlineThickness(1.f);
		}
		window_.draw(bg);

		if (hasFont_) {
			sf::Text txt(font_, items[i], 26);
			auto tb = txt.getLocalBounds();
			txt.setOrigin(tb.position + sf::Vector2f(tb.size.x / 2.f, 0.f));
			txt.setPosition({ cx, startY + i * (itemH + gap) + (itemH - tb.size.y) / 2.f - tb.position.y });
			if (sel) txt.setFillColor(sf::Color(255, 255, 0));
			else if (disabled) txt.setFillColor(sf::Color(60, 60, 60));
			else txt.setFillColor(sf::Color(200, 200, 200));
			window_.draw(txt);
		}

		if (sel) {
			sf::Text arrow(font_, ">", 26);
			if (hasFont_) {
				auto ab = arrow.getLocalBounds();
				arrow.setOrigin(ab.position + sf::Vector2f(ab.size.x / 2.f, 0.f));
				arrow.setPosition({ cx - itemW / 2.f - 20.f, startY + i * (itemH + gap) + (itemH - ab.size.y) / 2.f - ab.position.y });
				arrow.setFillColor(sf::Color(255, 255, 0));
				window_.draw(arrow);
			}
		}
	}
}

// seeds menu render wala: current seed + enter seed
void Pacman::renderSeedsMenu() {
	auto ws = window_.getSize();
	float cx = ws.x / 2.f;

	if (hasFont_) {
		sf::Text title(font_, "SEEDS", std::clamp(unsigned(ws.y / 16.f), 36u, 56u));
		title.setStyle(sf::Text::Bold);
		title.setFillColor(sf::Color(255, 220, 100));
		auto tb = title.getLocalBounds();
		title.setOrigin(tb.position + sf::Vector2f(tb.size.x / 2.f, 0.f));
		title.setPosition({ cx, ws.y * 0.08f });
		window_.draw(title);
	}

	const std::vector<std::string> items = { "SEED", "ENTER SEED", "BACK" };
	const float itemW = 460.f;
	const float itemH = 54.f;
	const float gap = 20.f;
	const int n = static_cast<int>(items.size());
	float startY = ws.y * 0.20f;

	for (int i = 0; i < n; ++i) {
		float y = startY + i * (itemH + gap);
		bool sel = (i == seedsIndex_);

		sf::RectangleShape bg({ itemW, itemH });
		bg.setPosition({ cx - itemW / 2.f, y });
		if (sel) {
			bg.setFillColor(sf::Color(60, 60, 70));
			bg.setOutlineColor(sf::Color(255, 255, 255));
			bg.setOutlineThickness(2.f);
		}
		else {
			bg.setFillColor(sf::Color(30, 30, 35));
			bg.setOutlineColor(sf::Color(80, 80, 80));
			bg.setOutlineThickness(1.f);
		}
		window_.draw(bg);

		if (hasFont_) {
			std::string label;
			if (i == 0) {
				label = "Current Seed:  " + std::to_string(seed_);
			}
			else if (i == 1) {
				label = seedInputActive_ ? "Enter Seed:  " + seedInputStr_ + "_" : "ENTER NEW SEED";
			}
			else {
				label = "BACK";
			}

			unsigned charSize = (i == 0) ? 20u : 24u;
			sf::Text txt(font_, label, charSize);
			if (i == 0) txt.setFillColor(sf::Color(180, 180, 200));
			else txt.setFillColor(sel ? sf::Color(255, 255, 0) : sf::Color(200, 200, 200));
			auto tb = txt.getLocalBounds();
			txt.setOrigin(tb.position + sf::Vector2f(tb.size.x / 2.f, 0.f));
			txt.setPosition({ cx, y + (itemH - tb.size.y) / 2.f - tb.position.y });
			window_.draw(txt);
		}

		if (sel && hasFont_) {
			sf::Text arrow(font_, ">", 24);
			auto ab = arrow.getLocalBounds();
			arrow.setOrigin(ab.position + sf::Vector2f(ab.size.x / 2.f, 0.f));
			arrow.setPosition({ cx - itemW / 2.f - 22.f, y + (itemH - ab.size.y) / 2.f - ab.position.y });
			arrow.setFillColor(sf::Color(255, 255, 0));
			window_.draw(arrow);
		}
	}
}

// settings menu render wala: volume bars + back
void Pacman::renderSettingsMenu() {
	auto ws = window_.getSize();
	float cx = ws.x / 2.f;

	if (hasFont_) {
		sf::Text title(font_, "SETTINGS", std::clamp(unsigned(ws.y / 16.f), 36u, 56u));
		title.setStyle(sf::Text::Bold);
		title.setFillColor(sf::Color(100, 200, 255));
		auto tb = title.getLocalBounds();
		title.setOrigin(tb.position + sf::Vector2f(tb.size.x / 2.f, 0.f));
		title.setPosition({ cx, ws.y * 0.10f });
		window_.draw(title);
	}

	struct VolItem { const char* label; float* value; };
	VolItem vols[] = {
		{"Master Volume", &masterVol_},
		{"Effect Volume", &effectVol_}
	};

	const float barW = 280.f;
	const float barH = 20.f;
	const float itemH = 60.f;
	const float gap = 20.f;
	float startY = ws.y * 0.28f;

	for (int i = 0; i < 2; ++i) {
		float y = startY + i * (itemH + gap);
		bool sel = (i == settingsIndex_);

		if (hasFont_) {
			sf::Text label(font_, vols[i].label, 22);
			label.setFillColor(sel ? sf::Color(255, 255, 0) : sf::Color(200, 200, 200));
			auto lb = label.getLocalBounds();
			label.setOrigin(lb.position + sf::Vector2f(lb.size.x / 2.f, 0.f));
			label.setPosition({ cx, y });
			window_.draw(label);

			sf::RectangleShape bar({ barW, barH });
			bar.setPosition({ cx - barW / 2.f, y + 28.f });
			bar.setFillColor(sf::Color(40, 40, 40));
			bar.setOutlineColor(sel ? sf::Color(255, 255, 255) : sf::Color(80, 80, 80));
			bar.setOutlineThickness(1.f);
			window_.draw(bar);

			float fill = *vols[i].value / 100.f;
			sf::RectangleShape fillRect({ barW * fill, barH });
			fillRect.setPosition({ cx - barW / 2.f, y + 28.f });
			fillRect.setFillColor(sel ? sf::Color(255, 255, 100) : sf::Color(150, 150, 150));
			window_.draw(fillRect);

			sf::Text pct(font_, std::to_string(static_cast<int>(*vols[i].value)) + "%", 18);
			pct.setFillColor(sf::Color(180, 180, 200));
			auto pb = pct.getLocalBounds();
			pct.setOrigin(pb.position + sf::Vector2f(0.f, pb.size.y / 2.f));
			pct.setPosition({ cx + barW / 2.f + 15.f, y + 28.f + barH / 2.f });
			window_.draw(pct);
		}
	}

	float backY = startY + 2 * (itemH + gap) + 20.f;
	sf::RectangleShape backBg({ 200.f, 50.f });
	backBg.setPosition({ cx - 100.f, backY });
	bool backSel = (settingsIndex_ == 2);
	if (backSel) {
		backBg.setFillColor(sf::Color(60, 60, 70));
		backBg.setOutlineColor(sf::Color(255, 255, 255));
		backBg.setOutlineThickness(2.f);
	}
	else {
		backBg.setFillColor(sf::Color(30, 30, 35));
		backBg.setOutlineColor(sf::Color(80, 80, 80));
		backBg.setOutlineThickness(1.f);
	}
	window_.draw(backBg);

	if (hasFont_) {
		sf::Text backTxt(font_, "BACK", 26);
		auto bb = backTxt.getLocalBounds();
		backTxt.setOrigin(bb.position + sf::Vector2f(bb.size.x / 2.f, 0.f));
		backTxt.setPosition({ cx, backY + (50.f - bb.size.y) / 2.f - bb.position.y });
		backTxt.setFillColor(backSel ? sf::Color(255, 255, 0) : sf::Color(200, 200, 200));
		window_.draw(backTxt);
	}
}

// ===========================================================================
// menu actions wala (new game / continue / seed / save-load)
// ===========================================================================
void Pacman::startNewGame() {
	if (!customSeedSet_) {
		seed_ = rng_();
	}
	customSeedSet_ = false;
	map_.loadGenerated(seed_);
	score_ = 0;
	lives_ = 3;
	level_ = 1;
	state_ = State::Playing;
	reset();
	inMenu_ = false;
	saveContinueData();
	bgMusic_.setVolume(masterVol_);
	bgMusic_.play();
}

void Pacman::startContinue() {
	// continue wala: save file pheri padhne taaki mid-session quit ko latest
	// seed aawos (run() start ma cached values stale huna sakxa)
	loadContinueData();
	if (!hasContinue_) return;
	map_.loadGenerated(continueSeed_);
	seed_ = continueSeed_;
	score_ = 0;
	lives_ = 1;
	level_ = 1;
	state_ = State::Playing;
	reset();
	inMenu_ = false;
	bgMusic_.setVolume(masterVol_);
	bgMusic_.play();
}

// custom seed wala: menu bata seed input garda
void Pacman::applySeed(uint32_t seed) {
	seed_ = seed;
	customSeedSet_ = true;
}

// save wala: seed/score/lives/level file ma
void Pacman::saveContinueData() {
	std::ostringstream ss;
	ss << "seed=" << seed_ << "\n";
	ss << "score=" << score_ << "\n";
	ss << "lives=" << lives_ << "\n";
	ss << "level=" << level_ << "\n";
	gameData_.saveGameState(ss.str());
}

// load wala: file bata continue values parse garxa
void Pacman::loadContinueData() {
	hasContinue_ = false;
	std::string gameState;
	if (!gameData_.loadGameState(gameState)) return;
	std::stringstream ss(gameState);
	std::string line;
	while (std::getline(ss, line)) {
		if (line.find("seed=") == 0) {
			continueSeed_ = static_cast<uint32_t>(std::strtoul(line.c_str() + 5, nullptr, 10));
		}
		else if (line.find("score=") == 0) {
			continueScore_ = std::atoi(line.c_str() + 6);
		}
		else if (line.find("lives=") == 0) {
			continueLives_ = std::atoi(line.c_str() + 6);
		}
		else if (line.find("level=") == 0) {
			continueLevel_ = std::atoi(line.c_str() + 6);
		}
	}
	hasContinue_ = true;
}

// sound settings wala: master/effect volume save + load
void Pacman::saveSoundSettings() {
	fileManager_->setVolumeData("pacman_master", masterVol_);
	fileManager_->setVolumeData("pacman_effect", effectVol_);
	fileManager_->saveAllVolumeData();
}

void Pacman::loadSoundSettings() {
	fileManager_->loadAllVolumeData();
	masterVol_ = fileManager_->getVolumeData("pacman_master", 90.f);
	effectVol_ = fileManager_->getVolumeData("pacman_effect", 65.f);
	masterVol_ = std::clamp(masterVol_, 0.f, 100.f);
	effectVol_ = std::clamp(effectVol_, 0.f, 100.f);
}

// volume update wala: effect volume sabai sounds ma lagaune
void Pacman::updateSoundVolumes() {
	if (foodSnd_) foodSnd_->setVolume(effectVol_);
	if (powerSnd_) powerSnd_->setVolume(effectVol_);
	if (ghostSnd_) ghostSnd_->setVolume(effectVol_);
	if (hurtSnd_) hurtSnd_->setVolume(effectVol_);
	if (gameOverSnd_) gameOverSnd_->setVolume(effectVol_);
	if (fruitSnd_) fruitSnd_->setVolume(effectVol_);
}

// fruit wala: empty tile (ghost house bahek) ma random spawn
void Pacman::spawnFruit() {
	std::vector<sf::Vector2f> candidates;
	for (int r = 0; r < Map::ROWS; ++r) {
		for (int c = 0; c < Map::COLS; ++c) {
			if (map_.tileChar(c, r) == ' ' && !map_.isGhostHouse(c, r))
				candidates.push_back({ float(c), float(r) });
		}
	}
	if (candidates.empty()) return;
	fruitPos_ = candidates[rng_() % candidates.size()];
	fruitIndex_ = static_cast<int>(rng_() % 6);
	fruitActive_ = true;
}

// ===========================================================================
// menu background animation wala (pacman + ghost dodayeko)
// ===========================================================================
void Pacman::loadMenuTextures() {
	if (!menuGhostTex_.loadFromFile("assets/pacman/ghost/blinky/left_1.png"))
		std::cerr << "Warning: failed to load menu ghost texture\n";

	auto ws = window_.getSize();
	float w = ws.x > 0 ? static_cast<float>(ws.x) : 800.f;
	float h = ws.y > 0 ? static_cast<float>(ws.y) : 600.f;
	menuAnimDir_ = static_cast<int>(rng_() % 4);
	menuDirTimer_ = 2.f + static_cast<float>(rng_() % 4);
	float margin = 120.f;
	switch (menuAnimDir_) {
	case 0: menuPacPos_ = { -margin, float(rng_() % static_cast<int>(h)) }; break;
	case 1: menuPacPos_ = { w + margin, float(rng_() % static_cast<int>(h)) }; break;
	case 2: menuPacPos_ = { float(rng_() % static_cast<int>(w)), -margin }; break;
	case 3: menuPacPos_ = { float(rng_() % static_cast<int>(w)), h + margin }; break;
	}
	menuGhostPos_ = menuPacPos_;
}

// menu animation update wala: direction change + screen wrap + frame toggle
void Pacman::updateMenuAnimation(float dt) {
	float speed = 360.f;
	float offset = 90.f;

	sf::Vector2f dirVecs[4] = { {1,0}, {-1,0}, {0,1}, {0,-1} };

	menuDirTimer_ -= dt;
	if (menuDirTimer_ <= 0.f) {
		int newDir;
		do {
			newDir = static_cast<int>(rng_() % 4);
		} while (newDir == menuAnimDir_);
		menuAnimDir_ = newDir;
		menuDirTimer_ = 2.f + static_cast<float>(rng_() % 4);
		menuGhostPos_ = menuPacPos_ + dirVecs[menuAnimDir_] * offset;
	}

	sf::Vector2f d = dirVecs[menuAnimDir_] * speed * dt;
	menuPacPos_ += d;
	menuGhostPos_ = menuPacPos_ + dirVecs[menuAnimDir_] * offset;

	auto ws = window_.getSize();
	float margin = 100.f;
	float wrapW = float(ws.x) + margin * 2.f;
	float wrapH = float(ws.y) + margin * 2.f;

	if (menuPacPos_.x > ws.x + margin) {
		menuPacPos_.x -= wrapW;
		menuGhostPos_.x -= wrapW;
	} else if (menuPacPos_.x < -margin) {
		menuPacPos_.x += wrapW;
		menuGhostPos_.x += wrapW;
	}
	if (menuPacPos_.y > ws.y + margin) {
		menuPacPos_.y -= wrapH;
		menuGhostPos_.y -= wrapH;
	} else if (menuPacPos_.y < -margin) {
		menuPacPos_.y += wrapH;
		menuGhostPos_.y += wrapH;
	}

	menuAnimTimer_ += dt;
	if (menuAnimTimer_ >= 0.12f) {
		menuAnimTimer_ -= 0.12f;
		menuAnimFrame_ = 1 - menuAnimFrame_;
	}
}

// menu background draw wala: grid + ghost + pacman sprites
void Pacman::drawMenuBackground() {
	auto gridWs = window_.getSize();
	sf::Color gridColor(255, 255, 255, 20);
	sf::VertexArray grid(sf::PrimitiveType::Lines);
	for (int gx = 0; gx <= static_cast<int>(gridWs.x); gx += 200) {
		grid.append(sf::Vertex({ float(gx), 0.f }, gridColor));
		grid.append(sf::Vertex({ float(gx), float(gridWs.y) }, gridColor));
	}
	for (int gy = 0; gy <= static_cast<int>(gridWs.y); gy += 200) {
		grid.append(sf::Vertex({ 0.f, float(gy) }, gridColor));
		grid.append(sf::Vertex({ float(gridWs.x), float(gy) }, gridColor));
	}
	window_.draw(grid);

	float scale = 2.5f;
	const int dirMap[4] = { 3, 2, 1, 0 };
	int texDir = dirMap[menuAnimDir_];

	if (menuGhostTex_.getSize().x > 0) {
		sf::Sprite ghost(menuGhostTex_);
		sf::Vector2f gs = { float(menuGhostTex_.getSize().x), float(menuGhostTex_.getSize().y) };
		ghost.setOrigin(gs / 2.f);
		ghost.setScale({ scale, scale });
		ghost.setPosition(menuGhostPos_);
		window_.draw(ghost);
	}

	if (playerTex_[texDir][0].getSize().x > 0) {
		const sf::Texture& tex = playerTex_[texDir][menuAnimFrame_];
		sf::Sprite pac(tex);
		sf::Vector2f ps = { float(tex.getSize().x), float(tex.getSize().y) };
		pac.setOrigin(ps / 2.f);
		pac.setScale({ scale, scale });
		pac.setPosition(menuPacPos_);
		window_.draw(pac);
	}
}
