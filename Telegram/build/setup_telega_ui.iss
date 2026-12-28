var
  TelegaParameters: TWizardPage;
  TelegaSidebar: TBitmapImage;
  TelegaBrand, TelegaVersion, TelegaWelcomeTitle, TelegaWelcomeText: TNewStaticText;
  TelegaFinishTitle, TelegaFinishText, TelegaProgressTitle, TelegaPercent: TNewStaticText;
  TelegaDesktopShortcut, TelegaStartShortcut, TelegaProxy: TNewCheckBox;
  TelegaPrimary, TelegaClose: TBitmapButton;
  TelegaBack, TelegaCancel: TBitmapButton;
  TelegaBackState, TelegaCancelState: Integer;
  TelegaDesktopRow, TelegaStartRow, TelegaProxyRow: TBitmapButton;
  TelegaRows: array[0..2] of TBitmapButton;
  TelegaOptions: array[0..2] of TNewCheckBox;
  TelegaOptionPosition, TelegaOptionFrom: array[0..2] of Double;
  TelegaOptionStarted: array[0..2] of Cardinal;
  TelegaProgressBar: TBitmapImage;
  TelegaProgressValue, TelegaProgressTarget: Double;
  TelegaAnimationTimer: THandle;
  TelegaPageStarted: Cardinal;
  TelegaPageDirection: Integer;
  TelegaPageMoving, TelegaMotionEnabled, TelegaInstalling: Boolean;

function TelegaGetCursorPos(var Position: TPoint): Boolean;
  external 'GetCursorPos@user32.dll stdcall';
function TelegaGetWindowRect(Window: HWND; var Bounds: TRect): Boolean;
  external 'GetWindowRect@user32.dll stdcall';
function TelegaGetFocus: HWND;
  external 'GetFocus@user32.dll stdcall';

function TelegaClock: Cardinal;
  external 'GetTickCount@kernel32.dll stdcall';
function TelegaSetTimer(Window: HWND; ID: THandle; Interval: Cardinal;
  Callback: THandle): THandle;
  external 'SetTimer@user32.dll stdcall';
function TelegaKillTimer(Window: HWND; ID: THandle): Boolean;
  external 'KillTimer@user32.dll stdcall';
function TelegaSystemParameter(Action, Param: Cardinal;
  var Value: Integer; Flags: Cardinal): Boolean;
  external 'SystemParametersInfoW@user32.dll stdcall';

function TelegaEase(Started: Cardinal; Duration: Integer): Double;
var
  Elapsed: Cardinal;
  Remaining: Double;
begin
  Elapsed := TelegaClock - Started;
  if Elapsed >= Duration then
    Result := 1
  else
  begin
    Remaining := 1 - Elapsed / Duration;
    Result := 1 - Remaining * Remaining * Remaining;
  end;
end;

function TelegaBlend(First, Last: TColor; Amount: Double): TColor;
var
  Channel, A, B: Integer;
begin
  Result := 0;
  for Channel := 0 to 2 do
  begin
    A := (First shr (8 * Channel)) and $FF;
    B := (Last shr (8 * Channel)) and $FF;
    Result := Result or (Round(A + (B - A) * Amount) shl (8 * Channel));
  end;
end;

function TelegaText(const Russian, English: String): String;
begin
  if ActiveLanguage = 'russian' then
    Result := Russian
  else
    Result := English;
end;

procedure TelegaPaintButton(Button: TBitmapButton; FillColor: TColor);
var
  W, H: Integer;
begin
  W := Button.Width * 2;
  H := Button.Height * 2;
  Button.Bitmap.Width := W;
  Button.Bitmap.Height := H;
  Button.Bitmap.Canvas.Brush.Color := $00221D19;
  Button.Bitmap.Canvas.Pen.Color := $00221D19;
  Button.Bitmap.Canvas.Rectangle(0, 0, W, H);
  Button.Bitmap.Canvas.Brush.Color := FillColor;
  Button.Bitmap.Canvas.Pen.Color := FillColor;
  Button.Bitmap.Canvas.RoundRect(0, 0, W, H, H, H);
  Button.Bitmap.Canvas.Font.Name := 'Segoe UI';
  Button.Bitmap.Canvas.Font.Height := -ScaleY(30);
  Button.Bitmap.Canvas.Font.Style := [fsBold];
  Button.Bitmap.Canvas.Font.Color := clWhite;
  Button.Bitmap.Canvas.TextOut(
    (W - Button.Bitmap.Canvas.TextWidth(Button.Caption)) div 2,
    (H - Button.Bitmap.Canvas.TextHeight(Button.Caption)) div 2,
    Button.Caption);
  Button.Stretch := True;
end;

procedure TelegaSyncButton(Button: TBitmapButton; Native: TNewButton;
  Position: TPoint;
  var PreviousState: Integer);
var
  Bounds: TRect;
  State, W, H, Radius: Integer;
  Fill, Outline, Foreground: TColor;
begin
  Button.Visible := Native.Visible;
  if not Button.Visible then
    Exit;
  Button.Enabled := Native.Enabled;
  State := 0;
  if not Native.Enabled then
    State := 3
  else if TelegaGetFocus = Native.Handle then
    State := 2
  else if TelegaGetWindowRect(Button.Handle, Bounds) and
    (Position.X >= Bounds.Left) and (Position.X < Bounds.Right) and
    (Position.Y >= Bounds.Top) and (Position.Y < Bounds.Bottom) then
    State := 1;
  if (PreviousState = State) and (Button.Caption = Native.Caption) then
    Exit;
  PreviousState := State;
  Button.Caption := Native.Caption;
  W := Button.Width * 2;
  H := Button.Height * 2;
  Radius := ScaleY(36);
  Fill := $00302A25;
  Outline := $0050443A;
  Foreground := $00F4ECE5;
  if State = 1 then
  begin
    Fill := $0041372D;
    Outline := $00775C45;
  end
  else if State = 2 then
  begin
    Fill := $0041372D;
    Outline := $00DAB89B;
  end
  else if State = 3 then
    Foreground := $0090877E;
  Button.Bitmap.Width := W;
  Button.Bitmap.Height := H;
  Button.Bitmap.Canvas.Brush.Color := $00221D19;
  Button.Bitmap.Canvas.Pen.Color := $00221D19;
  Button.Bitmap.Canvas.Rectangle(0, 0, W, H);
  Button.Bitmap.Canvas.Brush.Color := Fill;
  Button.Bitmap.Canvas.Pen.Color := Outline;
  Button.Bitmap.Canvas.RoundRect(1, 1, W - 1, H - 1, Radius, Radius);
  Button.Bitmap.Canvas.Font.Name := 'Segoe UI';
  Button.Bitmap.Canvas.Font.Height := -ScaleY(25);
  Button.Bitmap.Canvas.Font.Color := Foreground;
  Button.Bitmap.Canvas.TextOut(
    (W - Button.Bitmap.Canvas.TextWidth(Button.Caption)) div 2,
    (H - Button.Bitmap.Canvas.TextHeight(Button.Caption)) div 2,
    Button.Caption);
  Button.Invalidate;
end;

procedure TelegaSyncNavigation;
var
  Position: TPoint;
begin
  Position.X := -1;
  Position.Y := -1;
  TelegaGetCursorPos(Position);
  TelegaSyncButton(TelegaBack, WizardForm.BackButton, Position, TelegaBackState);
  TelegaSyncButton(TelegaCancel, WizardForm.CancelButton, Position, TelegaCancelState);
end;

procedure TelegaPaintOption(Button: TBitmapButton; Option: TNewCheckBox);
var
  W, H, X, Y, PillW, PillH, Knob: Integer;
  Position: Double;
begin
  Button.Caption := Option.Caption;
  if Option.Checked then
    Button.Caption := Button.Caption + TelegaText(' (включено)', ' (on)')
  else
    Button.Caption := Button.Caption + TelegaText(' (выключено)', ' (off)');
  W := Button.Width * 2;
  H := Button.Height * 2;
  Button.Bitmap.Width := W;
  Button.Bitmap.Height := H;
  Button.Bitmap.Canvas.Brush.Color := $00221D19;
  Button.Bitmap.Canvas.Pen.Color := $00221D19;
  Button.Bitmap.Canvas.Rectangle(0, 0, W, H);
  Button.Bitmap.Canvas.Brush.Color := $002C2825;
  Button.Bitmap.Canvas.Pen.Color := $002C2825;
  Button.Bitmap.Canvas.RoundRect(0, 0, W, H, ScaleX(28), ScaleY(28));
  Button.Bitmap.Canvas.Font.Name := 'Segoe UI';
  Button.Bitmap.Canvas.Font.Height := -ScaleY(29);
  Button.Bitmap.Canvas.Font.Color := clWhite;
  Button.Bitmap.Canvas.TextOut(ScaleX(30),
    (H - Button.Bitmap.Canvas.TextHeight(Option.Caption)) div 2,
    Option.Caption);
  PillW := ScaleX(68);
  PillH := ScaleY(36);
  X := W - PillW - ScaleX(28);
  Y := (H - PillH) div 2;
  Position := TelegaOptionPosition[Button.Tag];
  Button.Bitmap.Canvas.Brush.Color := TelegaBlend($00524C46, $00826750, Position);
  Button.Bitmap.Canvas.Pen.Color := Button.Bitmap.Canvas.Brush.Color;
  Button.Bitmap.Canvas.RoundRect(X, Y, X + PillW, Y + PillH, PillH, PillH);
  Knob := PillH - ScaleY(6);
  X := X + ScaleX(3) + Round((PillW - Knob - ScaleX(6)) * Position);
  Button.Bitmap.Canvas.Brush.Color := clWhite;
  Button.Bitmap.Canvas.Pen.Color := clWhite;
  Button.Bitmap.Canvas.Ellipse(X, Y + ScaleY(3), X + Knob, Y + ScaleY(3) + Knob);
  Button.Stretch := True;
end;

procedure TelegaOptionClick(Sender: TObject);
var
  Index: Integer;
begin
  Index := TBitmapButton(Sender).Tag;
  TelegaOptions[Index].Checked := not TelegaOptions[Index].Checked;
  TelegaOptionFrom[Index] := TelegaOptionPosition[Index];
  TelegaOptionStarted[Index] := TelegaClock;
  if not TelegaMotionEnabled then
    TelegaOptionPosition[Index] := Ord(TelegaOptions[Index].Checked);
  TelegaPaintOption(TelegaRows[Index], TelegaOptions[Index]);
end;

function TelegaOptionRow(Option: TNewCheckBox; Y, Index: Integer): TBitmapButton;
begin
  Result := TBitmapButton.Create(WizardForm);
  Result.Parent := TelegaParameters.Surface;
  Result.Tag := Index;
  Result.SetBounds(0, ScaleY(Y), ScaleX(384), ScaleY(48));
  Result.Cursor := crHand;
  Result.OnClick := @TelegaOptionClick;
  Option.Visible := False;
  TelegaRows[Index] := Result;
  TelegaOptions[Index] := Option;
  TelegaOptionPosition[Index] := Ord(Option.Checked);
  TelegaOptionFrom[Index] := TelegaOptionPosition[Index];
  TelegaPaintOption(Result, Option);
end;

procedure TelegaPaintProgress;
var
  W, H, Filled, Shine, Segment: Integer;
begin
  W := TelegaProgressBar.Width * 2;
  H := TelegaProgressBar.Height * 2;
  Filled := Round(W * TelegaProgressValue / 100);
  TelegaProgressBar.Bitmap.Width := W;
  TelegaProgressBar.Bitmap.Height := H;
  TelegaProgressBar.Bitmap.Canvas.Brush.Color := $00221D19;
  TelegaProgressBar.Bitmap.Canvas.Pen.Color := $00221D19;
  TelegaProgressBar.Bitmap.Canvas.Rectangle(0, 0, W, H);
  TelegaProgressBar.Bitmap.Canvas.Brush.Color := $003F3933;
  TelegaProgressBar.Bitmap.Canvas.Pen.Color := $003F3933;
  TelegaProgressBar.Bitmap.Canvas.RoundRect(0, 0, W, H, H, H);
  if TelegaInstalling and (Filled = 0) then
  begin
    Segment := W div 5;
    Shine := Round((TelegaClock mod 1300) / 1300.0 * (W - Segment));
    TelegaProgressBar.Bitmap.Canvas.Brush.Color := $00DAB89B;
    TelegaProgressBar.Bitmap.Canvas.Pen.Color := $00DAB89B;
    TelegaProgressBar.Bitmap.Canvas.RoundRect(Shine, 0, Shine + Segment, H, H, H);
  end
  else if Filled > 0 then
  begin
    TelegaProgressBar.Bitmap.Canvas.Brush.Color := $00DAB89B;
    TelegaProgressBar.Bitmap.Canvas.Pen.Color := $00DAB89B;
    TelegaProgressBar.Bitmap.Canvas.RoundRect(0, 0, Filled, H, H, H);
  end;
  TelegaProgressBar.Stretch := True;
  TelegaPercent.Caption := IntToStr(Round(TelegaProgressValue)) + ' %';
end;

procedure TelegaAnimate(Window: HWND; Msg: Cardinal; TimerID: THandle;
  Time: Cardinal);
var
  Index: Integer;
  Position, Target, Progress: Double;
begin
  TelegaSyncNavigation;
  if not TelegaMotionEnabled then
    Exit;
  for Index := 0 to 2 do
  begin
    Target := Ord(TelegaOptions[Index].Checked);
    Position := TelegaOptionFrom[Index] +
      (Target - TelegaOptionFrom[Index]) * TelegaEase(TelegaOptionStarted[Index], 180);
    if Abs(Position - TelegaOptionPosition[Index]) > 0.0001 then
    begin
      TelegaOptionPosition[Index] := Position;
      TelegaPaintOption(TelegaRows[Index], TelegaOptions[Index]);
    end;
  end;
  if TelegaPageMoving then
  begin
    Progress := TelegaEase(TelegaPageStarted, 220);
    WizardForm.OuterNotebook.Left := ScaleX(528) +
      Round(ScaleX(24) * TelegaPageDirection * (1 - Progress));
    if Progress >= 1 then
      TelegaPageMoving := False;
  end;
  if TelegaInstalling then
  begin
    TelegaProgressValue := TelegaProgressValue +
      (TelegaProgressTarget - TelegaProgressValue) * 0.2;
    if Abs(TelegaProgressTarget - TelegaProgressValue) < 0.05 then
      TelegaProgressValue := TelegaProgressTarget;
    TelegaPaintProgress;
  end;
end;

function TelegaLabel(Parent: TWinControl; const Caption: String;
  X, Y, W, H, Size: Integer; Bold: Boolean): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Parent;
  Result.AutoSize := False;
  Result.SetBounds(ScaleX(X), ScaleY(Y), ScaleX(W), ScaleY(H));
  Result.Caption := Caption;
  Result.Font.Name := 'Segoe UI';
  Result.Font.Size := Size;
  if Bold then
    Result.Font.Style := [fsBold];
  Result.WordWrap := True;
end;

function TelegaOption(const Caption: String; Y: Integer;
  Checked: Boolean): TNewCheckBox;
begin
  Result := TNewCheckBox.Create(WizardForm);
  Result.Parent := TelegaParameters.Surface;
  Result.SetBounds(ScaleX(12), ScaleY(Y), ScaleX(360), ScaleY(44));
  Result.Caption := Caption;
  Result.Checked := Checked;
  Result.Font.Size := 11;
end;

procedure TelegaCloseClick(Sender: TObject);
begin
  if WizardForm.RunList.Items.Count > 0 then
    WizardForm.RunList.Checked[0] := False;
  PostMessage(WizardForm.NextButton.Handle, $00F5, 0, 0);
end;

procedure TelegaPrimaryClick(Sender: TObject);
begin
  PostMessage(WizardForm.NextButton.Handle, $00F5, 0, 0);
end;

procedure TelegaBackClick(Sender: TObject);
begin
  PostMessage(WizardForm.BackButton.Handle, $00F5, 0, 0);
end;

procedure TelegaCancelClick(Sender: TObject);
begin
  PostMessage(WizardForm.CancelButton.Handle, $00F5, 0, 0);
end;

function TelegaProxyEnabled: Boolean;
var
  Index: Integer;
  Argument: String;
begin
  Result := TelegaProxy.Checked;
  if not WizardSilent then
    Exit;
  for Index := 1 to ParamCount do
  begin
    Argument := Uppercase(ParamStr(Index));
    if (Pos('/TASKS=', Argument) = 1) or (Pos('/MERGETASKS=', Argument) = 1) then
    begin
      Result := WizardIsTaskSelected('tgwsproxy');
      Exit;
    end;
  end;
end;

procedure InitializeWizard;
var
  SystemAnimations: Integer;
begin
  WizardForm.ClientWidth := ScaleX(960);
  WizardForm.ClientHeight := ScaleY(600);
  WizardForm.Font.Name := 'Segoe UI';
  WizardForm.Font.Size := 11;
  WizardForm.Caption := 'Telega Desktop Setup';
  WizardForm.OuterNotebook.SetBounds(ScaleX(528), ScaleY(44),
    ScaleX(384), ScaleY(466));
  WizardForm.InnerNotebook.SetBounds(0, 0, ScaleX(384), ScaleY(466));
  WizardForm.MainPanel.Visible := False;
  WizardForm.WizardBitmapImage.Visible := False;
  WizardForm.WizardBitmapImage2.Visible := False;
  WizardForm.WelcomeLabel1.Visible := False;
  WizardForm.WelcomeLabel2.Visible := False;
  WizardForm.FinishedHeadingLabel.Visible := False;
  WizardForm.FinishedLabel.Visible := False;
  WizardForm.RunList.Visible := False;
  WizardForm.BeveledLabel.Visible := False;
  WizardForm.BackButton.Left := -ScaleX(5000);
  WizardForm.CancelButton.Left := -ScaleX(5000);
  TelegaBack := TBitmapButton.Create(WizardForm);
  TelegaBack.Parent := WizardForm;
  TelegaBack.SetBounds(ScaleX(498), ScaleY(12), ScaleX(98), ScaleY(34));
  TelegaBack.Cursor := crHand;
  TelegaBack.Stretch := True;
  TelegaBack.TabStop := False;
  TelegaBack.OnClick := @TelegaBackClick;
  TelegaBackState := -1;
  TelegaCancel := TBitmapButton.Create(WizardForm);
  TelegaCancel.Parent := WizardForm;
  TelegaCancel.SetBounds(ScaleX(844), ScaleY(12), ScaleX(96), ScaleY(34));
  TelegaCancel.Cursor := crHand;
  TelegaCancel.Stretch := True;
  TelegaCancel.TabStop := False;
  TelegaCancel.OnClick := @TelegaCancelClick;
  TelegaCancelState := -1;
  WizardForm.NextButton.SetBounds(ScaleX(528), ScaleY(516), ScaleX(384), ScaleY(48));
  WizardForm.NextButton.Font.Size := 12;
  TelegaBack.BringToFront;
  TelegaCancel.BringToFront;

  ExtractTemporaryFile('telega-setup-sidebar.png');
  TelegaSidebar := TBitmapImage.Create(WizardForm);
  TelegaSidebar.Parent := WizardForm;
  TelegaSidebar.SetBounds(0, 0, ScaleX(480), ScaleY(600));
  TelegaSidebar.Stretch := True;
  TelegaSidebar.PngImage.LoadFromFile(ExpandConstant('{tmp}\telega-setup-sidebar.png'));
  TelegaBrand := TelegaLabel(WizardForm, '{#AppName}', 36, 476, 424, 52, 29, True);
  TelegaBrand.Font.Color := clWhite;
  TelegaVersion := TelegaLabel(WizardForm,
    TelegaText('Версия ', 'Version ') + '{#AppVersion}{#BuildLabel} [Lite]',
    36, 534, 424, 32, 12, False);
  TelegaVersion.Font.Color := clWhite;

  TelegaWelcomeTitle := TelegaLabel(WizardForm.WelcomePage,
    TelegaText('Установка Telega Desktop', 'Install Telega Desktop'),
    0, 156, 384, 76, 22, True);
  TelegaWelcomeText := TelegaLabel(WizardForm.WelcomePage,
    '{#AppVersion}{#BuildLabel} [Lite]', 0, 238, 384, 32, 12, False);

  TelegaParameters := CreateCustomPage(wpWelcome,
    TelegaText('Параметры установки', 'Installation options'), '');
  TelegaLabel(TelegaParameters.Surface,
    TelegaText('Параметры установки', 'Installation options'),
    0, 8, 384, 64, 22, True);
  TelegaLabel(TelegaParameters.Surface, TelegaText('Папка', 'Folder'),
    12, 88, 360, 28, 11, True);
  WizardForm.DirEdit.Parent := TelegaParameters.Surface;
  WizardForm.DirEdit.SetBounds(ScaleX(12), ScaleY(120), ScaleX(258), ScaleY(34));
  WizardForm.DirBrowseButton.Parent := TelegaParameters.Surface;
  WizardForm.DirBrowseButton.SetBounds(ScaleX(280), ScaleY(120), ScaleX(104), ScaleY(34));
  WizardForm.DirBrowseButton.Caption := TelegaText('Изменить', 'Change');
  TelegaLabel(TelegaParameters.Surface, TelegaText('Ярлыки', 'Shortcuts'),
    12, 180, 360, 28, 11, True);
  TelegaDesktopShortcut := TelegaOption(TelegaText('Рабочий стол', 'Desktop'),
    210, WizardIsTaskSelected('desktopicon'));
  TelegaStartShortcut := TelegaOption(TelegaText('Меню «Пуск»', 'Start menu'),
    258, not WizardForm.NoIconsCheck.Checked);
  TelegaLabel(TelegaParameters.Surface, TelegaText('Компоненты', 'Components'),
    12, 322, 360, 28, 11, True);
  TelegaProxy := TelegaOption('tg-ws-proxy', 350, True);
  TelegaLabel(TelegaParameters.Surface,
    TelegaText('Подключение через WebSocket', 'Connect over WebSocket'),
    32, 394, 340, 32, 11, False);

  TelegaProgressTitle := TelegaLabel(WizardForm.InstallingPage,
    TelegaText('Установка', 'Installing'), 0, 156, 384, 52, 22, True);
  WizardForm.ProgressGauge.SetBounds(0, ScaleY(228), ScaleX(384), ScaleY(8));
  WizardForm.StatusLabel.SetBounds(0, ScaleY(252), ScaleX(320), ScaleY(36));
  WizardForm.FilenameLabel.SetBounds(0, ScaleY(298), ScaleX(384), ScaleY(70));
  TelegaPercent := TelegaLabel(WizardForm.InstallingPage, '0 %',
    324, 252, 60, 32, 11, False);
  TelegaPercent.Alignment := taRightJustify;
  WizardForm.ProgressGauge.Visible := False;
  TelegaProgressBar := TBitmapImage.Create(WizardForm);
  TelegaProgressBar.Parent := WizardForm.InstallingPage;
  TelegaProgressBar.SetBounds(0, ScaleY(228), ScaleX(384), ScaleY(8));
  TelegaPaintProgress;

  TelegaFinishTitle := TelegaLabel(WizardForm.FinishedPage,
    TelegaText('Установка завершена', 'Installation complete'),
    0, 156, 384, 76, 22, True);
  TelegaFinishText := TelegaLabel(WizardForm.FinishedPage,
    '{#AppName} {#AppVersion}{#BuildLabel} [Lite]', 0, 238, 384, 44, 12, False);
  TelegaClose := TBitmapButton.Create(WizardForm);
  TelegaClose.Parent := WizardForm;
  TelegaClose.Caption := TelegaText('Закрыть', 'Close');
  TelegaClose.SetBounds(ScaleX(528), ScaleY(404), ScaleX(384), ScaleY(48));
  TelegaClose.OnClick := @TelegaCloseClick;
  TelegaClose.Cursor := crHand;
  TelegaPaintButton(TelegaClose, $00332D27);
  TelegaClose.Visible := False;
  TelegaPrimary := TBitmapButton.Create(WizardForm);
  TelegaPrimary.Parent := WizardForm;
  TelegaPrimary.Cursor := crHand;
  TelegaPrimary.OnClick := @TelegaPrimaryClick;
  TelegaDesktopRow := TelegaOptionRow(TelegaDesktopShortcut, 210, 0);
  TelegaStartRow := TelegaOptionRow(TelegaStartShortcut, 262, 1);
  TelegaProxyRow := TelegaOptionRow(TelegaProxy, 350, 2);
  SystemAnimations := 1;
  TelegaSystemParameter($1042, 0, SystemAnimations, 0);
  TelegaMotionEnabled := not WizardSilent and (SystemAnimations <> 0);
  TelegaPageDirection := 1;
  if not WizardSilent then
    TelegaAnimationTimer := TelegaSetTimer(WizardForm.Handle, 1, 16,
      CreateCallback(@TelegaAnimate));
  TelegaMotionEnabled := TelegaMotionEnabled and (TelegaAnimationTimer <> 0);
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = wpSelectDir) or (PageID = wpSelectProgramGroup) or
    (PageID = wpSelectTasks) or (PageID = wpReady);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  TelegaPageDirection := 1;
  if CurPageID = TelegaParameters.ID then
  begin
    if TelegaDesktopShortcut.Checked then
      WizardSelectTasks('desktopicon')
    else
      WizardSelectTasks('!desktopicon');
    WizardForm.NoIconsCheck.Checked := not TelegaStartShortcut.Checked;
  end;
end;

function BackButtonClick(CurPageID: Integer): Boolean;
begin
  TelegaPageDirection := -1;
  Result := True;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  TelegaInstalling := CurPageID = wpInstalling;
  TelegaPageStarted := TelegaClock;
  TelegaPageMoving := TelegaMotionEnabled;
  WizardForm.OuterNotebook.Left := ScaleX(528);
  TelegaClose.Visible := CurPageID = wpFinished;
  TelegaPrimary.Visible := (CurPageID = wpWelcome) or
    (CurPageID = TelegaParameters.ID) or (CurPageID = wpFinished);
  TelegaPrimary.SetBounds(ScaleX(528), ScaleY(516), ScaleX(384), ScaleY(48));
  TelegaPrimary.Caption := TelegaText('Установить', 'Install');
  TelegaPrimary.BringToFront;
  WizardForm.BackButton.Caption := #8592 + TelegaText('  Назад', '  Back');
  WizardForm.BackButton.Left := -ScaleX(5000);
  WizardForm.CancelButton.Left := -ScaleX(5000);
  TelegaSyncNavigation;
  WizardForm.NextButton.Top := ScaleY(516);
  if CurPageID = wpWelcome then
  begin
    WizardForm.NextButton.Top := ScaleY(348);
    WizardForm.NextButton.Caption := TelegaText('Установить', 'Install');
    TelegaPrimary.Top := ScaleY(348);
  end
  else if CurPageID = TelegaParameters.ID then
    WizardForm.NextButton.Caption := TelegaText('Установить', 'Install')
  else if CurPageID = wpFinished then
  begin
    WizardForm.FinishedHeadingLabel.Visible := False;
    WizardForm.FinishedLabel.Visible := False;
    WizardForm.RunList.Visible := False;
    WizardForm.NextButton.Top := ScaleY(348);
    WizardForm.NextButton.Caption := TelegaText('Запустить', 'Launch');
    TelegaPrimary.Top := ScaleY(348);
    TelegaPrimary.Caption := TelegaText('Запустить', 'Launch');
  end;
  WizardForm.NextButton.Visible := True;
  WizardForm.NextButton.Left := -ScaleX(5000);
  WizardForm.NextButton.TabStop := False;
  TelegaPaintButton(TelegaPrimary, $00826750);
  if TelegaPageMoving then
    WizardForm.OuterNotebook.Left := ScaleX(528) + ScaleX(24) * TelegaPageDirection;
end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
begin
  if MaxProgress > 0 then
  begin
    TelegaProgressTarget := CurProgress * 100.0 / MaxProgress;
    if not TelegaMotionEnabled then
    begin
      TelegaProgressValue := TelegaProgressTarget;
      TelegaPaintProgress;
    end;
  end;
end;

procedure DeinitializeSetup;
begin
  if TelegaAnimationTimer <> 0 then
    TelegaKillTimer(WizardForm.Handle, TelegaAnimationTimer);
end;
