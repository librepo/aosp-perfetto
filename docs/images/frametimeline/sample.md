## Janks explained

The jank types are defined in [JankInfo.h](http://cs/android/frameworks/native/libs/gui/include/gui/JankInfo.h?l=22). Since each app is written differently, there is no common way to go into the internals of the apps and specify what the reason for the jank was. Our goal is not to do this but rather, provide a quick way to tell if app was jank or if SurfaceFlinger was janky.
None
All good. No jank with the frame. The ideal state that should be aimed for.
App janks
AppDeadlineMissed
The app ran longer than expected causing a jank. We consider the total time taken by the app frame. This is calculated by using the choreographer wake-up as the start time and max(gpu, post time) as the end time. Post time is the time the frame was sent to SurfaceFlinger. Since the GPU usually runs in parallel, it could be that the gpu finished later than the post time. So we always take the max of the two.

BufferStuffing
This is more of a state than a jank. This happens if the app keeps sending new frames to SurfaceFlinger before the previous frame was even presented. The internal Buffer Queue is stuffed with buffers that are yet to be presented, hence the name, Buffer Stuffing. These extra buffers in the queue are presented only one after the other thus resulting in extra latency. 

This can also result in a stage where there are no more buffers for the app to use and it goes into a dequeue blocking wait.

The actual duration of work performed by the app might still be within the deadline, but due to the stuffed nature, all the frames will be presented at least one vsync late no matter how quickly the app finishes its work.

Frames will still be smooth in this state but there is an increased input latency associated with the late present.
SurfaceFlinger Janks
There are two ways SF can composite frames. 
Device Composition - uses a dedicated hardware
GPU/Client composition - uses GPU to composite
The reasons for why SF chooses one over the other are beyond the scope of this document. Timeline wise, an important thing to note is that performing device composition happens as a blocking call on the main thread. However, GPU composition happens in parallel. SF performs the necessary draw calls and then hands over the gpu fence to the display device. The display device then waits for the fence to be signaled, and then presents the frame.
SurfaceFlingerCpuDeadlineMissed
SF is expected to finish within the given deadline. If the main thread ran for longer than that, we call that as SurfaceFlingerCpuDeadlineMissed.
SF’s CPU time is the time spent on the main thread. This includes the entire composition time if device composition was used. If GPU composition was used, this includes the time to write the draw calls and handing over the frame to the GPU.
SurfaceFlingerGpuDeadlineMissed
The time taken by SF’s main thread on the CPU + the GPU composition time together were longer than expected. Here, the CPU time would have still been within the deadline but since the work on the GPU wasn’t ready on time, the frame got pushed to the next vsync.
DisplayHAL
DisplayHAL jank refers to the case where SF finished its work and sent the frame down to the HAL on time (since we don’t have details on how long the HAL takes, we assume anything that’s within the deadline as on time), but the frame wasn’t presented on the vsync. It was presented on the next vsync. It could be that SF did not give enough time for the HAL’s work or it could be that there was a genuine delay in the HAL’s work.

PredictionError
SF’s scheduler plans ahead the time to present the frames. However, this prediction sometimes drifts with the actual hardware vsync time. For example, a frame might have predicted present time as 20ms. However, due to this drift in estimation, the actual present time of the frame could be 23ms. We call this a prediction error in SF’s scheduler. The scheduler corrects itself periodically, so this drift isn’t permanent. However, the frames that had a drift in prediction will still be classified as jank for tracking purposes.
Unknown jank
As the name suggests, the reason for the jank is unknown in this case. An example here would be that SF or the App took longer than expected and missed the deadline but the frame was still presented early. The probability of such a jank happening is very low but not impossible.

