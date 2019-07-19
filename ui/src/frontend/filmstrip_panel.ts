import {Panel, PanelSize} from './panel';
import * as m from 'mithril';

export class FilmStripLinePanel extends Panel implements m.Component{
    view() {
        return m('.filmstrip_panel');
    }

    renderCanvas(ctx: CanvasRenderingContext2D, size: PanelSize) {
        var img = document.getElementById('video_pane2') as HTMLVideoElement;
        if (img != null) {
            let i = 0;
            img.onseeked = (event) => {
                let video = event.target as HTMLVideoElement;
                console.log('lalalall', i)
                ctx.drawImage(video, i * 75, size.height, 50, size.height);
                // ctx.fillRect(i * 100, size.height, 55, size.height);
                if(video.currentTime < video.duration - 1) {
                    video.currentTime += 1;
                    i++;
                }
            }
        img.currentTime = 0;
        }
    }

    createOffscreenCanvas() {
        var offScreenCanvas = document.createElement('canvas');
        offScreenCanvas.width = 1360;
        offScreenCanvas.height = 400;
        var context = offScreenCanvas.getContext("2d");
        if (context != null) {
            console.log('bambambam');
        context.fillStyle = 'orange';
        context.fillRect(10, 10, 200, 200);
        }
        return offScreenCanvas;
    }

    main() {
        this.createOffscreenCanvas();
    }
}