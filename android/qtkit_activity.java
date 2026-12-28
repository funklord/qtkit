package org.qtproject.qt.android;

import android.app.Activity;
import android.app.Application;
import android.content.ComponentCallbacks;
import android.content.res.Configuration;
import android.graphics.Insets;
import android.graphics.PixelFormat;
import android.graphics.SurfaceTexture;
import android.media.Image;
import android.media.ImageReader;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.TextureView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;

import java.util.Collections;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;
import java.util.concurrent.atomic.AtomicInteger;

/*
 * What Qt is not told of its activity, or never hears the end of
 * (project.md, *The activity*); brought into a program's package by
 * qtkit.pri and used by src/qtkit_activity.cpp and src/qtkit_text_size.cpp.
 *
 * In Qt's package because QtNative.activity(), QtRootLayout, QtWindow, its two
 * kinds of surface, QtDisplayManager and QtWindowInsetsController are package
 * private: a Qt that changes them fails the build, where reflection would go
 * quiet on a phone.
 */
public final class qtkit_activity {
	private qtkit_activity() {
	}

	/* On Android's thread; must not wait for Qt's. */
	private static native void scale_changed();

	/*
	 * A view in Qt's window hears the activity's configuration once the
	 * activity has the new one, which Qt does not wait for. It has no size
	 * and draws nothing.
	 */
	public static boolean watch_scale() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			final View watcher = new View(activity) {
				private int density = getResources().getConfiguration().densityDpi;

				@Override
				protected void onConfigurationChanged(Configuration now) {
					super.onConfigurationChanged(now);
					if (now.densityDpi == density) {
						return;
					}
					density = now.densityDpi;
					/* Once the rest of the window has heard of it too. */
					post(() -> scale_changed());
				}
			};
			((ViewGroup) activity.getWindow().getDecorView()).addView(watcher, 0, 0);
		});
		return true;
	}

	/* The density from the activity as it is now. On Qt's thread. */
	public static void read_scale() {
		final Activity activity = QtNative.activity();
		if (activity != null) {
			QtDisplayManager.updateScreenDensity(activity);
		}
	}

	/* On Android's thread; must not wait for Qt's. */
	private static native void text_changed(float scale);

	/* The owner's text size, whenever it changes. The program may be back in
	 * front before Android has told it, and need not have been away. */
	public static boolean watch_text() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> activity.registerComponentCallbacks(new ComponentCallbacks() {
			private float scale = activity.getResources().getConfiguration().fontScale;

			@Override
			public void onConfigurationChanged(Configuration now) {
				if (now.fontScale != scale) {
					scale = now.fontScale;
					text_changed(scale);
				}
			}

			@Override
			@SuppressWarnings("deprecation")
			public void onLowMemory() {
			}
		}));
		return true;
	}

	/* Must not wait for Qt's thread, which answers by answered(). */
	private static native void ask(int number);

	private static final AtomicInteger asked = new AtomicInteger();
	private static volatile int answered;

	/* From Qt's thread, the number it was asked. Two threads ask, and may pass
	 * each other. */
	public static void answered(int number) {
		if (number - answered > 0) {
			answered = number;
		}
	}

	/* How often Qt's thread is asked for an answer once the activity is stopped,
	 * for as long as it is likeliest to wait, and then: with each it wakes. */
	private static final int SOON_MS = 250;
	private static final int SOON_FOR_MS = 10000;
	private static final int LATER_MS = 1000;

	/* The activity while it is stopped, and null otherwise. */
	private static volatile Activity stopped;
	private static Handler watch;
	/* One for each window, as two cannot draw into the same. Made on first need
	 * and kept: Qt may still be drawing into it. */
	private static final Map<View, ImageReader> spares = new WeakHashMap<>();

	/* A thread of its own: what it looks for has both others standing still. */
	private static synchronized Handler watch() {
		if (watch == null) {
			final HandlerThread thread = new HandlerThread("qtkit surface watch");
			thread.start();
			watch = new Handler(thread.getLooper());
		}
		return watch;
	}

	/*
	 * Painting as it is put away, or later, Qt's thread waits for a surface
	 * that a stopped activity is not given. So it is asked to answer, again and
	 * again, and where it has not by the next time, it is given one nobody
	 * sees. That a thread was only busy costs nothing: Qt passes over a window
	 * it has asked no surface for, and lets go of all others as it hears of
	 * the stop.
	 */
	public static boolean watch_stops() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		watch();
		activity.getApplication().registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityStarted(Activity which) {
				if (which == stopped) {
					stopped = null;
				}
			}

			@Override
			public void onActivityStopped(Activity which) {
				if (which != QtNative.activity()) {
					return;
				}
				stopped = which;
				final long now = SystemClock.uptimeMillis();
				watch.removeCallbacksAndMessages(null);
				ask_behind(which, now + SOON_FOR_MS);
			}

			@Override
			public void onActivityDestroyed(Activity which) {
				if (which == stopped) {
					stopped = null;
				}
			}

			@Override
			public void onActivityCreated(Activity which, Bundle state) {
			}

			@Override
			public void onActivityResumed(Activity which) {
			}

			@Override
			public void onActivityPaused(Activity which) {
			}

			@Override
			public void onActivitySaveInstanceState(Activity which, Bundle state) {
			}
		});
		return true;
	}

	private static void ask_behind(Activity activity, long soon_until) {
		final int number = asked.incrementAndGet();
		ask(number);
		final long now = SystemClock.uptimeMillis();
		look_behind(activity, soon_until, number, now, now < soon_until ? SOON_MS : LATER_MS);
	}

	/* In `wait` ms, and where there is no answer again after twice as long. */
	private static void look_behind(Activity activity, long soon_until, int number, long since, long wait) {
		final long due = SystemClock.uptimeMillis() + wait;
		watch.postDelayed(() -> {
			if (stopped != activity) {
				return;
			}
			final long now = SystemClock.uptimeMillis();
			/* Late, it was stood still itself: Android freezes the whole process
			 * after a minute or so behind, and Qt's thread has not had its turn
			 * since. */
			if (answered - number >= 0 || now - due > LATER_MS) {
				ask_behind(activity, soon_until);
				return;
			}
			activity.runOnUiThread(() -> release(activity, now - since));
			look_behind(activity, soon_until, number, since, wait * 2);
		}, wait);
	}

	/* The suspend queued behind the wait takes the surface away again, and
	 * starting brings the real one. */
	private static void release(Activity activity, long silent) {
		if (stopped != activity) {
			return;
		}
		final int windows = feed(activity.getWindow().getDecorView());
		/* Not by Qt's log, whose thread is the one that waits. */
		Log.i("qtkit.activity", "Qt's thread silent for " + silent + " ms with the activity stopped; "
		      + windows + " window(s) given a surface nobody sees");
	}

	private static synchronized Surface spare(View window) {
		ImageReader spare = spares.get(window);
		if (spare == null) {
			spare = ImageReader.newInstance(64, 64, PixelFormat.RGBA_8888, 2);
			/* A handler of its own: what waits on the watch's is dropped at each stop. */
			spare.setOnImageAvailableListener(reader -> {
				final Image image = reader.acquireLatestImage();
				if (image != null) {
					image.close();
				}
			}, new Handler(watch().getLooper()));
			spares.put(window, spare);
		}
		return spare.getSurface();
	}

	private static int feed(View view) {
		int windows = 0;
		if (view instanceof QtWindow) {
			((QtWindow) view).onSurfaceChanged(spare(view));
			windows++;
		}
		if (view instanceof ViewGroup) {
			final ViewGroup group = (ViewGroup) view;
			for (int i = 0; i < group.getChildCount(); i++) {
				windows += feed(group.getChildAt(i));
			}
		}
		return windows;
	}

	/*
	 * The window's size as it is now. Qt drops what Android says of it from
	 * when its platform is made until its first event is handled, seconds later
	 * on a slow phone. Laid out or turned in between, the program had a screen
	 * of no size with nothing drawn, or the size of the way the phone was held
	 * before. The size Qt has already changes nothing.
	 */
	public static boolean tell_size() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			final ViewGroup content = activity.findViewById(android.R.id.content);
			for (int i = 0; content != null && i < content.getChildCount(); i++) {
				final View view = content.getChildAt(i);
				if (view instanceof QtRootLayout && view.getWidth() > 0 && view.getHeight() > 0) {
					QtDisplayManager.handleLayoutSizeChanged(view.getWidth(), view.getHeight());
				}
			}
		});
		return true;
	}

	private static final int ANSWER_MS = 1000;

	/* Android's thread's alone. */
	private static Handler front;
	/* What a window draws on, a view for each; it goes with its view. */
	private static final Set<View> known = Collections.newSetFromMap(new WeakHashMap<>());

	/*
	 * A window's surface, which Qt can miss. Qt's thread asks Android's for one
	 * and only then notes that it has asked; a surface that comes before the
	 * note is passed over, and the thread waits for it for good. So whenever
	 * Android has made one, Qt's thread is asked to answer, and where it does
	 * not within a second it is told of the surface again, by the call that
	 * told it first. A thread that was only busy draws once more, so each next
	 * time comes after twice as long.
	 */
	public static boolean watch_surfaces() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			front = new Handler(Looper.getMainLooper());
			// Before Qt has set its own, at the first keyboard, these are the manifest's.
			if ((activity.getWindow().getAttributes().softInputMode
			        & WindowManager.LayoutParams.SOFT_INPUT_MASK_ADJUST) == 0) {
				Log.i("qtkit.activity", "no android:windowSoftInputMode in the manifest: Android moves the whole window "
				        + "for the keyboard, down from the top for a field up there; adjustResize makes it lower instead");
			}
			final View top = activity.getWindow().getDecorView();
			top.getViewTreeObserver().addOnGlobalLayoutListener(() -> {
				find_surfaces(top);
				keep_room_for_keyboard(activity, top);
			});
			find_surfaces(top);
		});
		return true;
	}

	/*
	 * With adjustResize the keyboard's room comes to Qt's window as part of the
	 * bars, in the insets handed down to it. After each layout Qt reads them of
	 * the root instead, where the keyboard is apart, and makes the page as high
	 * as without one: and a move from one field to the next lays it out. They
	 * are handed down again only as they change, so it is done here, straight to
	 * the content, as what is over it keeps them. Posted, to come after Qt's
	 * reading, which is posted too. Unchanged they lay nothing out.
	 */
	private static void keep_room_for_keyboard(Activity activity, View top) {
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || !keyboard_makes_lower(activity, top)) {
			return;
		}
		top.post(() -> {
			final View content = activity.findViewById(android.R.id.content);
			if (content == null || !keyboard_makes_lower(activity, top)) {
				return;
			}
			final WindowInsets insets = top.getRootWindowInsets();
			final int bars = WindowInsets.Type.systemBars();
			content.dispatchApplyWindowInsets(new WindowInsets.Builder(insets)
			        .setInsets(bars, Insets.max(insets.getInsets(bars), insets.getInsets(WindowInsets.Type.ime()))).build());
		});
	}

	private static boolean keyboard_makes_lower(Activity activity, View top) {
		final WindowInsets insets = top.getRootWindowInsets();
		return insets != null && insets.isVisible(WindowInsets.Type.ime())
		        && (activity.getWindow().getAttributes().softInputMode & WindowManager.LayoutParams.SOFT_INPUT_MASK_ADJUST)
		            == WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE;
	}

	private static void find_surfaces(View view) {
		if (view instanceof QtSurface) {
			if (known.add(view)) {
				watch_surface((QtSurface) view);
			}
		} else if (view instanceof QtTextureView) {
			if (known.add(view)) {
				watch_surface((QtTextureView) view);
			}
		} else if (view instanceof ViewGroup) {
			final ViewGroup group = (ViewGroup) view;
			for (int i = 0; i < group.getChildCount(); i++) {
				find_surfaces(group.getChildAt(i));
			}
		}
	}

	/* The first window's. */
	private static void watch_surface(QtSurface view) {
		final SurfaceHolder holder = view.getHolder();
		final Runnable again = () -> view.surfaceCreated(holder);
		holder.addCallback(new SurfaceHolder.Callback() {
			@Override
			public void surfaceCreated(SurfaceHolder made) {
				ask_after(view, again);
			}

			@Override
			public void surfaceChanged(SurfaceHolder changed, int format, int width, int height) {
			}

			@Override
			public void surfaceDestroyed(SurfaceHolder gone) {
			}
		});
		/* There before it was found: its making was not heard here. */
		if (has_surface(view)) {
			ask_after(view, again);
		}
	}

	/* And every later one's, which has a single listener: Qt's own. */
	private static void watch_surface(QtTextureView view) {
		final Runnable again = () -> view.onSurfaceTextureAvailable(view.getSurfaceTexture(), view.getWidth(), view.getHeight());
		view.setSurfaceTextureListener(new TextureView.SurfaceTextureListener() {
			@Override
			public void onSurfaceTextureAvailable(SurfaceTexture texture, int width, int height) {
				view.onSurfaceTextureAvailable(texture, width, height);
				ask_after(view, again);
			}

			@Override
			public void onSurfaceTextureSizeChanged(SurfaceTexture texture, int width, int height) {
				view.onSurfaceTextureSizeChanged(texture, width, height);
			}

			@Override
			public boolean onSurfaceTextureDestroyed(SurfaceTexture texture) {
				return view.onSurfaceTextureDestroyed(texture);
			}

			@Override
			public void onSurfaceTextureUpdated(SurfaceTexture texture) {
				view.onSurfaceTextureUpdated(texture);
			}
		});
		if (has_surface(view)) {
			ask_after(view, again);
		}
	}

	private static boolean has_surface(View view) {
		if (!view.isAttachedToWindow()) {
			return false;
		}
		return view instanceof QtSurface ? ((QtSurface) view).getHolder().getSurface().isValid()
		                                 : ((QtTextureView) view).isAvailable();
	}

	private static void ask_after(View view, Runnable again) {
		final int number = asked.incrementAndGet();
		ask(number);
		final long since = SystemClock.uptimeMillis();
		front.postDelayed(() -> look_for_answer(view, again, number, since), ANSWER_MS);
	}

	private static void look_for_answer(View view, Runnable again, int number, long since) {
		/* A surface gone meanwhile is asked after anew when it is back. */
		if (answered - number >= 0 || !has_surface(view)) {
			return;
		}
		final long silent = SystemClock.uptimeMillis() - since;
		/* Not by Qt's log, whose thread is the one that waits. */
		Log.w("qtkit.activity", "Qt's thread silent for " + silent + " ms after a window's surface was made; told of it again");
		again.run();
		front.postDelayed(() -> look_for_answer(view, again, number, since), silent);
	}

	private static final int END_MS = 1000;

	/*
	 * The end of the activity, swiped away among the recent ones say. Qt ends
	 * the process there, on Android's thread, which waits for Qt's; and that
	 * one, closing its windows, may paint once more and wait for a surface,
	 * which Android's thread alone would make. The process stayed, and every
	 * later start stood at its picture. So once the end has taken a second the
	 * windows are given a surface from a thread that waits for neither.
	 */
	public static boolean watch_end() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.getApplication().registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityDestroyed(Activity which) {
				if (which != activity || which.isChangingConfigurations()) {
					return;
				}
				final Handler end = new Handler(watch().getLooper());
				end.postDelayed(new Runnable() {
					@Override
					public void run() {
						final int windows = feed(which.getWindow().getDecorView());
						Log.w("qtkit.activity", "the program has not ended a while after its activity; "
						      + windows + " window(s) given a surface nobody sees");
						end.postDelayed(this, END_MS);
					}
				}, END_MS);
			}

			@Override
			public void onActivityCreated(Activity which, Bundle state) {
			}

			@Override
			public void onActivityStarted(Activity which) {
			}

			@Override
			public void onActivityResumed(Activity which) {
			}

			@Override
			public void onActivityPaused(Activity which) {
			}

			@Override
			public void onActivityStopped(Activity which) {
			}

			@Override
			public void onActivitySaveInstanceState(Activity which, Bundle state) {
			}
		});
		return true;
	}

	/* On Android's thread; must not wait for Qt's, which answers by
	 * show_bars(). */
	private static native void bars_wanted();

	/*
	 * Android's bars, which Qt hides for good after an app that hid them. As
	 * the program comes back Qt looks whether the status bar is there, and
	 * takes one that is away for a full screen of its own, which it then asks
	 * for. But it is the film's or the game's before it that has hidden it. So
	 * each time Qt has looked, its thread says whether a window is a full
	 * screen, and where none is the bars are asked for again.
	 */
	public static boolean keep_bars() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		/* Before that Qt goes by flags of its own window. */
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
			return true;
		}
		final Handler after = new Handler(Looper.getMainLooper());
		activity.runOnUiThread(() -> activity.getWindow().getDecorView().getViewTreeObserver().addOnWindowFocusChangeListener(focus -> {
			if (focus) {
				after.post(() -> bars_wanted());
			}
		}));
		activity.getApplication().registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityResumed(Activity which) {
				if (which == QtNative.activity()) {
					after.post(() -> bars_wanted());
				}
			}

			@Override
			public void onActivityCreated(Activity which, Bundle state) {
			}

			@Override
			public void onActivityStarted(Activity which) {
			}

			@Override
			public void onActivityPaused(Activity which) {
			}

			@Override
			public void onActivityStopped(Activity which) {
			}

			@Override
			public void onActivitySaveInstanceState(Activity which, Bundle state) {
			}

			@Override
			public void onActivityDestroyed(Activity which) {
			}
		});
		return true;
	}

	/* From Qt's thread: no window is a full screen. `under` is whether one is
	 * drawn under the bars, as Qt has it, which is then to stay so. */
	public static void show_bars(boolean under) {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return;
		}
		activity.runOnUiThread(() -> {
			final WindowInsets insets = activity.getWindow().getDecorView().getRootWindowInsets();
			if (insets == null || insets.isVisible(WindowInsets.Type.statusBars())) {
				return;
			}
			Log.i("qtkit.activity", "Android's bars were away as the program came back, with no window a full screen; asked for again");
			if (under) {
				QtWindowInsetsController.showExpanded(activity);
			} else {
				QtWindowInsetsController.showNormal(activity);
			}
		});
	}
}
