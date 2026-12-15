using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;
using ChaosConfig.Core;

namespace ChaosConfig.Controls
{
	/// <summary>
	/// A question in the style of Elden Ring's message boxes: a black band that fades out to the sides, framed by thin
	/// golden lines, the text in the middle in the serif font, the answers below. Replaces the Windows MessageBox.
	/// </summary>
	public sealed class EldenDialog : Window
	{
		MessageBoxResult _result;

		EldenDialog(Window a_owner, string a_message, MessageBoxButton a_buttons)
		{
			Owner = a_owner;
			Title = Loc.T("Window.Title");
			WindowStyle = WindowStyle.None;
			AllowsTransparency = true;
			Background = Brushes.Transparent;
			ResizeMode = ResizeMode.NoResize;
			ShowInTaskbar = false;
			SizeToContent = SizeToContent.WidthAndHeight;
			WindowStartupLocation = WindowStartupLocation.CenterOwner;
			UseLayoutRounding = true;
			FontFamily = (FontFamily)Application.Current.FindResource("UiFont");
			Foreground = (Brush)Application.Current.FindResource("Text");
			TextOptions.SetTextFormattingMode(this, TextFormattingMode.Display);
			AutomationProperties.SetName(this, a_message);

			var message = new TextBlock {
				Text = a_message,
				FontSize = 19,
				TextWrapping = TextWrapping.Wrap,
				TextAlignment = TextAlignment.Center,
				MaxWidth = 460,
				Margin = new Thickness(0, 22, 0, 22),
				HorizontalAlignment = HorizontalAlignment.Center,
				Foreground = (Brush)Application.Current.FindResource("TextBright"),
			};

			var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Center, Margin = new Thickness(0, 22, 0, 0) };
			void Add(string a_key, MessageBoxResult a_result, bool a_default, bool a_cancel)
			{
				var button = new Button {
					Content = Loc.T(a_key),
					MinWidth = 120,
					Margin = new Thickness(7, 0, 7, 0),
					IsDefault = a_default,
					IsCancel = a_cancel,
				};
				if (a_default) {
					button.Style = (Style)Application.Current.FindResource("PrimaryButton");
				}
				button.Click += (_, _) => {
					_result = a_result;
					if (!a_cancel) {  // a cancel button closes the dialog by itself (IsCancel)
						DialogResult = a_result == MessageBoxResult.Yes || a_result == MessageBoxResult.OK;
					}
				};
				buttons.Children.Add(button);
			}

			switch (a_buttons) {
			case MessageBoxButton.YesNoCancel:
				Add("Dialog.Yes", MessageBoxResult.Yes, true, false);
				Add("Dialog.No", MessageBoxResult.No, false, false);
				Add("Dialog.Cancel", MessageBoxResult.Cancel, false, true);
				break;
			case MessageBoxButton.YesNo:
				Add("Dialog.Yes", MessageBoxResult.Yes, true, false);
				Add("Dialog.No", MessageBoxResult.No, false, true);
				break;
			case MessageBoxButton.OKCancel:
				Add("Dialog.Ok", MessageBoxResult.OK, true, false);
				Add("Dialog.Cancel", MessageBoxResult.Cancel, false, true);
				break;
			default:
				Add("Dialog.Ok", MessageBoxResult.OK, true, true);
				break;
			}
			_result = a_buttons == MessageBoxButton.OK ? MessageBoxResult.OK : a_buttons == MessageBoxButton.YesNo ? MessageBoxResult.No : MessageBoxResult.Cancel;

			var ornament = (Style)Application.Current.FindResource("Ornament");
			var content = new StackPanel { Margin = new Thickness(80, 30, 80, 32) };
			content.Children.Add(new Control { Style = ornament, Width = 420 });
			content.Children.Add(message);
			content.Children.Add(new Rectangle { Height = 1, Width = 420, Fill = (Brush)Application.Current.FindResource("FadeBoth") });
			content.Children.Add(buttons);

			// black in the middle, fading out to the sides; thin golden lines at the top and bottom
			var band = new LinearGradientBrush { StartPoint = new Point(0, 0), EndPoint = new Point(1, 0) };
			band.GradientStops.Add(new GradientStop(Color.FromArgb(0xC0, 0x06, 0x05, 0x04), 0));
			band.GradientStops.Add(new GradientStop(Color.FromArgb(0xF7, 0x0A, 0x09, 0x07), 0.2));
			band.GradientStops.Add(new GradientStop(Color.FromArgb(0xF7, 0x0A, 0x09, 0x07), 0.8));
			band.GradientStops.Add(new GradientStop(Color.FromArgb(0xC0, 0x06, 0x05, 0x04), 1));

			var frame = new Grid();
			frame.Children.Add(new Border { Background = band });
			frame.Children.Add(new Rectangle { Height = 1, VerticalAlignment = VerticalAlignment.Top, Fill = (Brush)Application.Current.FindResource("FadeBoth") });
			frame.Children.Add(new Rectangle { Height = 1, VerticalAlignment = VerticalAlignment.Bottom, Fill = (Brush)Application.Current.FindResource("FadeBoth") });
			frame.Children.Add(content);

			Content = new Border {
				Child = frame,
				Effect = new System.Windows.Media.Effects.DropShadowEffect { BlurRadius = 40, ShadowDepth = 0, Opacity = 0.9, Color = Colors.Black },
				Margin = new Thickness(30),
			};

			MouseLeftButtonDown += (_, e) => {
				if (e.ButtonState == MouseButtonState.Pressed) {
					DragMove();
				}
			};
		}

		/// <summary>Shows the question over the owner window and returns the answer.</summary>
		public static MessageBoxResult Ask(Window a_owner, string a_message, MessageBoxButton a_buttons)
		{
			var dialog = new EldenDialog(a_owner, a_message, a_buttons);
			dialog.ShowDialog();
			return dialog._result;
		}
	}
}
