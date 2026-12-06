// ChaosWatch - App: the M5Stack CoreS3's on-screen controls (included at the end of App.cpp when CW_UI_CORES3 is set).
//
// The CoreS3 has no yellow / blue keys and no bezel: the top bar, the left rail and three panels (HOME, SETUP, HELP) stand in
// for them. What the watch does while a key is HELD is a latch here, so one finger is enough:
//   FACE (top left)  -> HOME: pick one of the six modes, open SETUP or HELP          (watch: blue tap / yellow + blue)
//   <  name  >       -> previous / next sound of the mode                            (watch: yellow tap, forward only)
//   FX               -> latch the punch-in FX: touches on the play surface drive it  (watch: hold yellow + drag)
//   REC              -> start sampling the mic; a tap anywhere stops it              (watch: hold blue)
//   rail S0..S3      -> the mode's four soft buttons                                 (watch: bezel 12 / 3 / 6 / 9 o'clock)
//   power key        -> HOME / back
// s3Filter() runs first in onTouches(): a finger belongs to what it STARTED on. Fingers that start on a button or a panel are
// handled here (press = action, some repeat while held); fingers that start on the play surface are passed on (max 2).

int App::s3Filter(const TouchPt* in, int n, TouchPt* out) {
  int nOut = 0;
  for (auto& f : s3f_) f.seen = false;
  for (int i = 0; i < n; ++i) {
    const TouchPt& pt = in[i];
    S3Finger* f = nullptr;
    for (auto& s : s3f_)
      if (s.on && s.id == pt.id) { f = &s; break; }
    if (!f) {
      for (auto& s : s3f_)
        if (!s.on) { f = &s; break; }
      if (!f) continue;
      f->on = true;
      f->id = pt.id;
      f->btn = 0;
      m_.s3Panel = s3Panel_;  // screenOf() reads the model
      s3::Screen scr = s3::screenOf(m_);
      f->play = scr == s3::SCR_PLAY && s3::inXYArea(pt.x, pt.y);
      if (f->play) {
        s3DownMs_ = nowMs_ ? nowMs_ : 1;
      } else {
        f->btn = (uint8_t)s3::buttonAt(scr, pt.x, pt.y);
        if (f->btn) s3Press(f->btn, pt.x, false);
        m_.s3Panel = s3Panel_;  // screenOf() reads the model: keep it current for the next finger of this call
      }
    }
    f->seen = true;
    if (!f->play) continue;
    if (s3::screenOf(m_) != s3::SCR_PLAY) { f->play = false; continue; }  // a panel opened under a playing finger: it is done
    if (nOut < 2) out[nOut++] = pt;
  }
  for (auto& f : s3f_) {
    if (!f.on || f.seen) continue;
    if (f.btn && f.btn == s3Held_) s3Held_ = 0;
    f.on = false;
  }
  return nOut;
}

void App::s3Press(int btn, int px, bool repeat) {
  s3Last_ = (uint8_t)btn;
  s3LastMs_ = nowMs_ ? nowMs_ : 1;
  if (!repeat) {
    s3Held_ = (uint8_t)btn;
    s3HeldX_ = px;
    s3RepeatMs_ = nowMs_ + 450;
  }
  switch (btn) {
    case s3::B_HOME:
      pianoStop();
      e_->touch(false, m_.tx, 1.f - m_.ty);
      s3Panel_ = 1;
      break;
    case s3::B_PREV: case s3::B_NEXT: case s3::B_NAME:
      progDir_ = btn == s3::B_PREV ? -1 : 1;
      (this->*desc(m_.mode).yellow)();
      progDir_ = 1;
      break;
    case s3::B_FX:
      if (fxHeld_) keyHoldEnd(Key::A);
      else keyHoldStart(Key::A);
      break;
    case s3::B_REC: keyHoldStart(Key::B); break;
    case s3::B_RECSTOP: keyHoldEnd(Key::B); break;
    case s3::B_SOFT0: case s3::B_SOFT1: case s3::B_SOFT2: case s3::B_SOFT3: ringPress(btn - s3::B_SOFT0); break;
    case s3::B_MODE0: case s3::B_MODE1: case s3::B_MODE2: case s3::B_MODE3: case s3::B_MODE4: case s3::B_MODE5:
      s3Panel_ = 0;
      setMode((Mode)(btn - s3::B_MODE0));
      break;
    case s3::B_SETUP: s3Panel_ = 0; s3Page_ = 0; openMenu(true); break;
    case s3::B_HELP: s3Panel_ = 0; openHelp((int)m_.mode); break;
    case s3::B_HOMECLOSE: s3Panel_ = 0; break;
    case s3::B_PGPREV: case s3::B_PGNEXT: {
      int d = btn == s3::B_PGPREV ? -1 : 1;
      if (m_.overlay == Overlay::HELP) { setHelpPage(m_.helpPage + d); break; }
      int pages = s3::menuPages(m_.menuCount);
      s3Page_ = (uint8_t)((s3Page_ + d + pages) % pages);
      armedItem_ = -1;
      rebuildMenu();
      break;
    }
    case s3::B_CLOSE: openMenu(false); break;  // (also leaves HELP) saves the settings
    default:
      if (btn >= s3::B_CELL0 && btn <= s3::B_CELL7 && m_.overlay == Overlay::MENU) {
        int row = s3Page_ * s3::kMenuPerPage + (btn - s3::B_CELL0);
        if (row >= m_.menuCount) break;
        int item = menuItems_[row];
        // only plain value rows repeat while held: a held finger must never confirm a destructive row or rebuild a sample set
        bool steps = item == MI_SCALE || item == MI_KEY || item == MI_OCT || item == MI_BPM || item == MI_FX || item == MI_VOL;
        if (repeat && !steps) break;
        m_.menuSel = row;
        menuTap(row, s3::menuCellDir(px));
      }
      break;
  }
}

// power key: stop a recording / leave a panel / toggle HOME
void App::s3Power() {
  if (recording_) { keyHoldEnd(Key::B); return; }
  if (m_.overlay == Overlay::MENU || m_.overlay == Overlay::HELP) { openMenu(false); return; }
  if (s3Panel_) { s3Panel_ = 0; return; }
  s3Press(s3::B_HOME, 0, true);
}

void App::s3Update() {
  if (s3Held_ && s3::buttonRepeats((s3::Btn)s3Held_) && (int32_t)(nowMs_ - s3RepeatMs_) >= 0) {
    s3Press(s3Held_, s3HeldX_, true);
    s3RepeatMs_ = nowMs_ + (s3Held_ >= s3::B_CELL0 ? 130 : 260);
  }
  int pages = s3::menuPages(m_.menuCount);
  if (s3Page_ >= pages) s3Page_ = (uint8_t)(pages - 1);
  m_.s3Panel = s3Panel_;
  m_.s3Held = s3Held_;
  m_.s3Last = s3Last_;
  m_.s3LastMs = s3LastMs_;
  m_.s3Page = s3Page_;
  m_.fxArmed = fxHeld_;
  m_.touchDownMs = s3DownMs_;
  switch (m_.mode) {
    case Mode::PADS: m_.programCount = Engine::numPrograms(1); break;
    case Mode::SAMPLE: m_.programCount = Engine::numPrograms(2); break;
    case Mode::PIANO: m_.programCount = kNumPianoTimbres; break;
    case Mode::GUITAR: m_.programCount = 3; break;
    default: m_.programCount = Engine::numPrograms(0); break;
  }
}
